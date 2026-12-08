#include "forge/render/Renderer.hpp"

#include "IblGenerator.hpp"
#include "RenderShaders.hpp"
#include "forge/assets/AssetImporters.hpp"
#include "forge/assets/SceneSerializer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace forge::render {

namespace {

struct alignas(16) FrameUboData {
    forge::math::Mat4 viewProj{1.0f};
    forge::math::Mat4 invViewProj{1.0f};
    forge::math::Mat4 view{1.0f};
    std::array<forge::math::Mat4, 3> cascadeLightSpace{
        forge::math::Mat4(1.0f), forge::math::Mat4(1.0f), forge::math::Mat4(1.0f)};
    forge::math::Mat4 spotLightSpace{1.0f};
    forge::math::Vec4 cascadeSplits{12.0f, 35.0f, 100.0f, 0.0f};
    forge::math::Vec4 cameraPos{0.0f, 3.0f, 7.0f, 1.0f};
    forge::math::Vec4 dirLightDir{-0.45f, -0.78f, -0.42f, 3.2f};
    forge::math::Vec4 dirLightColor{1.0f, 0.96f, 0.90f, 1.0f};
    forge::math::Vec4 spotLightPosRange{0.0f};
    forge::math::Vec4 spotLightDirCos{0.0f, -1.0f, 0.0f, 0.9f};
    forge::math::Vec4 spotLightColorInt{0.0f};
    forge::math::Vec4 spotAngles{0.93f, 0.80f, 0.0f, 0.0f};
    forge::math::Vec4 fogColorDensity{0.68f, 0.77f, 0.89f, 0.008f};
    std::array<forge::math::Vec4, 16> pointPosRadius{};
    std::array<forge::math::Vec4, 16> pointColorIntensity{};
    std::uint32_t pointLightCount{0};
    float time{0.0f};
    float exposure{1.05f};
    float bloomIntensity{0.25f};
    forge::math::Vec4 debugParams{0.0f, 8.0f, 4.0f, 16.0f};
    forge::math::Vec4 clipParams{0.1f, 250.0f, 0.0f, 0.0f};
};

struct ShadowPushConstants {
    forge::math::Mat4 lightSpaceModel{1.0f};
    std::uint32_t hasSkin{0};
};

struct PbrPushConstants {
    forge::math::Mat4 model{1.0f};
    forge::math::Vec4 baseColor{1.0f};
    forge::math::Vec4 emissiveAndAo{0.0f, 0.0f, 0.0f, 1.0f};
    forge::math::Vec4 pbrParams{0.1f, 0.5f, 1.0f, 0.5f}; // x=metallic, y=roughness, z=uvScale, w=alphaCutoff
    std::array<std::uint32_t, 4> drawMeta{0U, 0U, 0U, 0U}; // x=entityId, y=flags(1:skin,2:array,4:cutout,8:a2c)
};
static_assert(sizeof(PbrPushConstants) == 128, "PbrPushConstants must fit 128-byte Vulkan min limit");

struct PostPushConstants {
    std::uint32_t selectedEntityId{0};
    float exposure{1.05f};
    float bloomIntensity{0.25f};
    float ssaoStrength{0.55f};
    float applyGamma{1.0f};
    float debugBypass{0.0f};
    float brightness{1.0f};
    float gamma{2.2f};
    float fxaaEnabled{1.0f};
};

struct DebugLineVertex {
    forge::math::Vec3 pos{0.0f};
    forge::math::Vec4 color{1.0f};
};

constexpr std::uint32_t kMaxDebugLineVerts = 65536;

struct alignas(16) ParticleUboData {
    forge::math::Mat4 viewProj{1.0f};
    forge::math::Vec4 camRight{1.0f, 0.0f, 0.0f, 0.0f};
    forge::math::Vec4 camUp{0.0f, 1.0f, 0.0f, 0.0f};
    forge::math::Vec4 nearFarViewport{0.1f, 250.0f, 1.0f / 1280.0f, 1.0f / 720.0f};
};

struct SpritePushConstants {
    forge::math::Mat4 ortho{1.0f};
    float srgbToLinear{0.0f};
};

constexpr std::uint32_t kShadowAtlasSize = 2048;
constexpr std::uint32_t kShadowQuadSize = 1024;
constexpr std::uint32_t kMaxSpriteQuads = 16384;

forge::math::Mat4 ComputeCascadeMatrix(const forge::math::Vec3& center,
                                       const forge::math::Vec3& lightDir,
                                       float halfExtent) {
    const forge::math::Vec3 dir = glm::normalize(lightDir);
    const forge::math::Vec3 up =
        std::abs(dir.y) > 0.98f ? forge::math::Vec3(0, 0, 1) : forge::math::Vec3(0, 1, 0);
    const forge::math::Mat4 lView = glm::lookAt(center - dir * 40.0f, center, up);
    forge::math::Mat4 lProj =
        glm::ortho(-halfExtent, halfExtent, -halfExtent, halfExtent, 0.5f, 120.0f);
    lProj[1][1] *= -1.0f;
    return lProj * lView;
}

} // namespace

void SpriteBatch2D::RecordRun(rhi::ITexture* texture, std::uint32_t addedIndexCount) {
    if (addedIndexCount == 0) {
        return;
    }
    const std::uint32_t startOffset =
        static_cast<std::uint32_t>(m_indices.size()) - addedIndexCount;
    if (!m_runs.empty() && m_runs.back().texture == texture &&
        m_runs.back().indexOffset + m_runs.back().indexCount == startOffset) {
        m_runs.back().indexCount += addedIndexCount;
    } else {
        m_runs.push_back({startOffset, addedIndexCount, texture});
    }
}

void SpriteBatch2D::DrawQuad(float x,
                             float y,
                             float w,
                             float h,
                             const forge::math::Vec4& color,
                             float u0,
                             float v0,
                             float u1,
                             float v1,
                             rhi::ITexture* texture) {
    const std::uint32_t base = static_cast<std::uint32_t>(m_vertices.size());
    m_vertices.push_back({{x, y}, {u0, v0}, color});
    m_vertices.push_back({{x + w, y}, {u1, v0}, color});
    m_vertices.push_back({{x + w, y + h}, {u1, v1}, color});
    m_vertices.push_back({{x, y + h}, {u0, v1}, color});
    m_indices.insert(m_indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    RecordRun(texture, 6);
}

void SpriteBatch2D::DrawQuadRotated(float cx,
                                    float cy,
                                    float w,
                                    float h,
                                    float angleRad,
                                    const forge::math::Vec4& color,
                                    rhi::ITexture* texture,
                                    float u0,
                                    float v0,
                                    float u1,
                                    float v1) {
    const float hw = w * 0.5f;
    const float hh = h * 0.5f;
    const float c = std::cos(angleRad);
    const float s = std::sin(angleRad);
    auto rot = [&](float lx, float ly) -> forge::math::Vec2 {
        return {cx + lx * c - ly * s, cy + lx * s + ly * c};
    };
    const std::uint32_t base = static_cast<std::uint32_t>(m_vertices.size());
    m_vertices.push_back({rot(-hw, -hh), {u0, v0}, color});
    m_vertices.push_back({rot(hw, -hh), {u1, v0}, color});
    m_vertices.push_back({rot(hw, hh), {u1, v1}, color});
    m_vertices.push_back({rot(-hw, hh), {u0, v1}, color});
    m_indices.insert(m_indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    RecordRun(texture, 6);
}

void SpriteBatch2D::DrawCircle(float cx,
                               float cy,
                               float radius,
                               const forge::math::Vec4& color,
                               int segments) {
    const int segs = std::max(8, segments);
    const std::uint32_t centerIdx = static_cast<std::uint32_t>(m_vertices.size());
    m_vertices.push_back({{cx, cy}, {0.5f, 0.5f}, color});
    constexpr float kTwoPi = 6.28318530718f;
    for (int i = 0; i <= segs; ++i) {
        const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(segs);
        m_vertices.push_back(
            {{cx + std::cos(a) * radius, cy + std::sin(a) * radius}, {0.5f, 0.5f}, color});
    }
    const std::uint32_t added = static_cast<std::uint32_t>(segs) * 3U;
    for (int i = 0; i < segs; ++i) {
        m_indices.push_back(centerIdx);
        m_indices.push_back(centerIdx + 1U + static_cast<std::uint32_t>(i));
        m_indices.push_back(centerIdx + 2U + static_cast<std::uint32_t>(i));
    }
    RecordRun(nullptr, added);
}

void SpriteBatch2D::DrawRing(float cx,
                             float cy,
                             float innerRadius,
                             float outerRadius,
                             float startAngleRad,
                             float endAngleRad,
                             const forge::math::Vec4& color,
                             int segments) {
    const int segs = std::max(6, segments);
    const std::uint32_t base = static_cast<std::uint32_t>(m_vertices.size());
    for (int i = 0; i <= segs; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(segs);
        const float a = startAngleRad + (endAngleRad - startAngleRad) * t;
        const float ca = std::cos(a);
        const float sa = std::sin(a);
        m_vertices.push_back({{cx + ca * innerRadius, cy + sa * innerRadius}, {0.5f, 0.5f}, color});
        m_vertices.push_back({{cx + ca * outerRadius, cy + sa * outerRadius}, {0.5f, 0.5f}, color});
    }
    for (int i = 0; i < segs; ++i) {
        const std::uint32_t k = base + static_cast<std::uint32_t>(i) * 2U;
        m_indices.insert(m_indices.end(), {k, k + 1U, k + 3U, k, k + 3U, k + 2U});
    }
    RecordRun(nullptr, static_cast<std::uint32_t>(segs) * 6U);
}

void SpriteBatch2D::DrawLine(float x0,
                             float y0,
                             float x1,
                             float y1,
                             float thickness,
                             const forge::math::Vec4& color) {
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-4f) {
        return;
    }
    const float cx = (x0 + x1) * 0.5f;
    const float cy = (y0 + y1) * 0.5f;
    const float angle = std::atan2(dy, dx);
    DrawQuadRotated(cx, cy, len, thickness, angle, color);
}

void SpriteBatch2D::DrawRectOutline(float x,
                                    float y,
                                    float w,
                                    float h,
                                    float thickness,
                                    const forge::math::Vec4& color) {
    DrawQuad(x, y, w, thickness, color);
    DrawQuad(x, y + h - thickness, w, thickness, color);
    DrawQuad(x, y + thickness, thickness, std::max(0.0f, h - 2.0f * thickness), color);
    DrawQuad(x + w - thickness, y + thickness, thickness, std::max(0.0f, h - 2.0f * thickness),
             color);
}

void SpriteBatch2D::DrawText(const assets::FontAtlasData& font,
                             rhi::ITexture* fontTexture,
                             float x,
                             float y,
                             float scale,
                             const forge::math::Vec4& color,
                             std::string_view text) {
    if (fontTexture == nullptr || text.empty()) {
        return;
    }
    float cursorX = x;
    float baselineY = y + font.pixelHeight * 0.80f * scale;
    for (const char ch : text) {
        if (ch == '\n') {
            cursorX = x;
            baselineY += font.pixelHeight * 1.18f * scale;
            continue;
        }
        const auto code = static_cast<unsigned char>(ch);
        if (code < 32U || code >= 128U) {
            continue;
        }
        const auto& g = font.asciiGlyphs[code - 32U];
        const float gx = cursorX + g.x0 * scale;
        const float gy = baselineY + g.y0 * scale;
        const float gw = (g.x1 - g.x0) * scale;
        const float gh = (g.y1 - g.y0) * scale;
        if (gw > 0.01f && gh > 0.01f) {
            DrawQuad(gx, gy, gw, gh, color, g.u0, g.v0, g.u1, g.v1, fontTexture);
        }
        cursorX += g.advance * scale;
    }
}

float SpriteBatch2D::MeasureTextWidth(const assets::FontAtlasData& font,
                                      float scale,
                                      std::string_view text) {
    float maxW = 0.0f;
    float curW = 0.0f;
    for (const char ch : text) {
        if (ch == '\n') {
            maxW = std::max(maxW, curW);
            curW = 0.0f;
            continue;
        }
        const auto code = static_cast<unsigned char>(ch);
        if (code >= 32U && code < 128U) {
            curW += font.asciiGlyphs[code - 32U].advance * scale;
        }
    }
    return std::max(maxW, curW);
}

bool Renderer::Init(rhi::IGpuDevice* device, rhi::TextureFormat outputFormat) {
    if (device == nullptr) {
        return false;
    }
    m_device = device;
    m_outputFormat = outputFormat;
    m_maxMsaaSamples = std::min(4U, m_device->MaxMsaaSamples());

    m_shadowAtlas = m_device->CreateTexture(
        {kShadowAtlasSize, kShadowAtlasSize, 1, rhi::TextureFormat::D32_FLOAT,
         rhi::TextureUsage::DepthStencilAttachment | rhi::TextureUsage::Sampled, false, true});

    const std::uint8_t whitePx[4] = {255, 255, 255, 255};
    const std::uint8_t flatNormPx[4] = {128, 128, 255, 255};
    const std::uint8_t blackPx[4] = {0, 0, 0, 255};
    const std::uint8_t defaultMrPx[4] = {255, 255, 255, 255};

    m_whiteTexture = m_device->CreateTexture(
        {1, 1, 1, rhi::TextureFormat::RGBA8_SRGB, rhi::TextureUsage::Sampled}, whitePx);
    m_flatNormalTexture = m_device->CreateTexture(
        {1, 1, 1, rhi::TextureFormat::RGBA8_UNORM, rhi::TextureUsage::Sampled}, flatNormPx);
    m_blackTexture = m_device->CreateTexture(
        {1, 1, 1, rhi::TextureFormat::RGBA8_SRGB, rhi::TextureUsage::Sampled}, blackPx);
    m_defaultMrTexture = m_device->CreateTexture(
        {1, 1, 1, rhi::TextureFormat::RGBA8_UNORM, rhi::TextureUsage::Sampled}, defaultMrPx);
    m_whiteArrayTexture = m_device->CreateTexture(
        {1, 1, 1, rhi::TextureFormat::RGBA8_SRGB, rhi::TextureUsage::Sampled, false, true, false,
         1.0f, false, true, 1},
        whitePx);
    m_flatNormalArrayTexture = m_device->CreateTexture(
        {1, 1, 1, rhi::TextureFormat::RGBA8_UNORM, rhi::TextureUsage::Sampled, false, true, false,
         1.0f, false, true, 1},
        flatNormPx);

    const auto atlasData = assets::CreateParticleAtlasTexture(256);
    m_particleAtlas = UploadTexture(atlasData, true, true);

    auto ibl = GenerateProceduralIbl(m_device, {-0.45f, -0.78f, -0.42f});
    m_envCubemap = std::move(ibl.envCubemap);
    m_irradianceCubemap = std::move(ibl.irradianceCubemap);
    m_prefilteredCubemap = std::move(ibl.prefilteredCubemap);
    m_brdfLut = std::move(ibl.brdfLut);

    m_frameUbo = m_device->CreateBuffer({sizeof(FrameUboData), rhi::BufferUsage::Uniform, true});
    m_particleUbo =
        m_device->CreateBuffer({sizeof(ParticleUboData), rhi::BufferUsage::Uniform, true});
    m_particleSsbo = m_device->CreateBuffer(
        {kMaxParticles * sizeof(ParticleGpuInstance), rhi::BufferUsage::Storage, true});

    std::vector<forge::math::Mat4> identityBones(128, forge::math::Mat4(1.0f));
    m_boneSsbo = m_device->CreateBuffer(
        {128ULL * sizeof(forge::math::Mat4), rhi::BufferUsage::Storage, true},
        identityBones.data());

    m_spriteVb = m_device->CreateBuffer(
        {kMaxSpriteQuads * 4ULL * sizeof(SpriteVertex), rhi::BufferUsage::Vertex, true});
    m_spriteIb = m_device->CreateBuffer(
        {kMaxSpriteQuads * 6ULL * sizeof(std::uint32_t), rhi::BufferUsage::Index, true});
    m_debugLineVb = m_device->CreateBuffer(
        {kMaxDebugLineVerts * sizeof(DebugLineVertex), rhi::BufferUsage::Vertex, true});
    m_pickReadback = m_device->CreateBuffer({16, rhi::BufferUsage::TransferDst, true});

    // Vertex layout for assets::Vertex
    rhi::VertexLayout meshLayout;
    meshLayout.stride = sizeof(assets::Vertex);
    meshLayout.attributes = {
        {0, static_cast<std::uint32_t>(offsetof(assets::Vertex, position)),
         rhi::VertexFormat::Float3},
        {1, static_cast<std::uint32_t>(offsetof(assets::Vertex, normal)),
         rhi::VertexFormat::Float3},
        {2, static_cast<std::uint32_t>(offsetof(assets::Vertex, uv)), rhi::VertexFormat::Float2},
        {3, static_cast<std::uint32_t>(offsetof(assets::Vertex, color)), rhi::VertexFormat::Float4},
        {4, static_cast<std::uint32_t>(offsetof(assets::Vertex, tangent)),
         rhi::VertexFormat::Float4},
        {5, static_cast<std::uint32_t>(offsetof(assets::Vertex, joints)), rhi::VertexFormat::Int4},
        {6, static_cast<std::uint32_t>(offsetof(assets::Vertex, weights)),
         rhi::VertexFormat::Float4},
    };

    // 1. Shadow pipeline
    rhi::PipelineDesc shadowDesc;
    shadowDesc.vertexSpirv = shaders::kShadowVertSpv;
    shadowDesc.fragmentSpirv = shaders::kShadowFragSpv;
    shadowDesc.vertexLayout = meshLayout;
    shadowDesc.colorFormat = rhi::TextureFormat::Unknown;
    shadowDesc.depthFormat = rhi::TextureFormat::D32_FLOAT;
    shadowDesc.cullMode = rhi::CullMode::Front;
    shadowDesc.depthTest = true;
    shadowDesc.depthWrite = true;
    shadowDesc.pushConstantSize = sizeof(ShadowPushConstants);
    shadowDesc.storageBufferBindings = 1;
    shadowDesc.depthBiasConstant = 1.25f;
    shadowDesc.depthBiasSlope = 2.0f;
    m_shadowPipeline = m_device->CreateGraphicsPipeline(shadowDesc);

    // 2. Sky pipeline (Reversed-Z far == 0.0 -> GreaterEqual)
    rhi::PipelineDesc skyDesc;
    skyDesc.vertexSpirv = shaders::kSkyVertSpv;
    skyDesc.fragmentSpirv = shaders::kSkyFragSpv;
    skyDesc.colorFormat = rhi::TextureFormat::RGBA16_FLOAT;
    skyDesc.depthFormat = rhi::TextureFormat::D32_FLOAT;
    skyDesc.cullMode = rhi::CullMode::None;
    skyDesc.depthTest = true;
    skyDesc.depthWrite = false;
    skyDesc.depthCompare = rhi::CompareOp::GreaterEqual;
    skyDesc.uniformBufferBindings = 1;
    skyDesc.textureBindings = 1;
    m_skyPipeline = m_device->CreateGraphicsPipeline(skyDesc);

    // 3. PBR HDR pipelines (Reversed-Z -> Greater)
    rhi::PipelineDesc pbrDesc;
    pbrDesc.vertexSpirv = shaders::kPbrVertSpv;
    pbrDesc.fragmentSpirv = shaders::kPbrFragSpv;
    pbrDesc.vertexLayout = meshLayout;
    pbrDesc.colorFormat = rhi::TextureFormat::RGBA16_FLOAT;
    pbrDesc.depthFormat = rhi::TextureFormat::D32_FLOAT;
    pbrDesc.cullMode = rhi::CullMode::Back;
    pbrDesc.depthTest = true;
    pbrDesc.depthWrite = true;
    pbrDesc.depthCompare = rhi::CompareOp::Greater;
    pbrDesc.pushConstantSize = sizeof(PbrPushConstants);
    pbrDesc.uniformBufferBindings = 1;
    pbrDesc.textureBindings = 11;
    pbrDesc.storageBufferBindings = 1;
    m_pbrPipeline = m_device->CreateGraphicsPipeline(pbrDesc);

    rhi::PipelineDesc cutoutDesc = pbrDesc;
    cutoutDesc.cullMode = rhi::CullMode::None;
    m_pbrCutoutPipeline = m_device->CreateGraphicsPipeline(cutoutDesc);

    rhi::PipelineDesc translucentDesc = pbrDesc;
    translucentDesc.cullMode = rhi::CullMode::None;
    translucentDesc.depthWrite = false;
    translucentDesc.blendMode = rhi::BlendMode::AlphaBlend;
    m_pbrTranslucentPipeline = m_device->CreateGraphicsPipeline(translucentDesc);

    rhi::PipelineDesc wireDesc = pbrDesc;
    wireDesc.wireframe = true;
    wireDesc.cullMode = rhi::CullMode::None;
    wireDesc.depthCompare = rhi::CompareOp::GreaterEqual;
    m_pbrWirePipeline = m_device->CreateGraphicsPipeline(wireDesc);

    rhi::VertexLayout debugLineLayout;
    debugLineLayout.stride = sizeof(DebugLineVertex);
    debugLineLayout.attributes = {
        {0, static_cast<std::uint32_t>(offsetof(DebugLineVertex, pos)), rhi::VertexFormat::Float3},
        {1, static_cast<std::uint32_t>(offsetof(DebugLineVertex, color)),
         rhi::VertexFormat::Float4},
    };
    rhi::PipelineDesc debugLineDesc;
    debugLineDesc.vertexSpirv = shaders::kDebugLineVertSpv;
    debugLineDesc.fragmentSpirv = shaders::kDebugLineFragSpv;
    debugLineDesc.vertexLayout = debugLineLayout;
    debugLineDesc.colorFormat = rhi::TextureFormat::RGBA16_FLOAT;
    debugLineDesc.depthFormat = rhi::TextureFormat::D32_FLOAT;
    debugLineDesc.cullMode = rhi::CullMode::None;
    debugLineDesc.depthTest = true;
    debugLineDesc.depthWrite = false;
    debugLineDesc.depthCompare = rhi::CompareOp::GreaterEqual;
    debugLineDesc.topology = rhi::PrimitiveTopology::LineList;
    debugLineDesc.pushConstantSize = sizeof(forge::math::Mat4);
    m_debugLinePipeline = m_device->CreateGraphicsPipeline(debugLineDesc);

    if (m_maxMsaaSamples > 1U) {
        auto makeMsaa = [&](rhi::PipelineDesc d, bool a2c = false) {
            d.sampleCount = m_maxMsaaSamples;
            d.hasResolve = true;
            d.alphaToCoverage = a2c;
            return m_device->CreateGraphicsPipeline(d);
        };
        m_skyMsaaPipeline = makeMsaa(skyDesc);
        m_pbrMsaaPipeline = makeMsaa(pbrDesc);
        m_pbrCutoutMsaaPipeline = makeMsaa(cutoutDesc, true);
        m_pbrTranslucentMsaaPipeline = makeMsaa(translucentDesc, false);
        m_pbrWireMsaaPipeline = makeMsaa(wireDesc);
        m_debugLineMsaaPipeline = makeMsaa(debugLineDesc);
    }

    // 4. Entity ID pipeline (Reversed-Z 1x depth for picking & SSAO)
    rhi::PipelineDesc idDesc;
    idDesc.vertexSpirv = shaders::kIdVertSpv;
    idDesc.fragmentSpirv = shaders::kIdFragSpv;
    idDesc.vertexLayout = meshLayout;
    idDesc.colorFormat = rhi::TextureFormat::RGBA8_UNORM;
    idDesc.depthFormat = rhi::TextureFormat::D32_FLOAT;
    idDesc.cullMode = rhi::CullMode::Back;
    idDesc.depthTest = true;
    idDesc.depthWrite = true;
    idDesc.depthCompare = rhi::CompareOp::Greater;
    idDesc.pushConstantSize = sizeof(PbrPushConstants);
    idDesc.uniformBufferBindings = 1;
    idDesc.storageBufferBindings = 1;
    m_idPipeline = m_device->CreateGraphicsPipeline(idDesc);

    // 5. SSAO + Bilateral Blur pipelines
    rhi::PipelineDesc ssaoDesc;
    ssaoDesc.vertexSpirv = shaders::kFullscreenVertSpv;
    ssaoDesc.fragmentSpirv = shaders::kSsaoFragSpv;
    ssaoDesc.colorFormat = rhi::TextureFormat::RGBA8_UNORM;
    ssaoDesc.cullMode = rhi::CullMode::None;
    ssaoDesc.depthTest = false;
    ssaoDesc.depthWrite = false;
    ssaoDesc.uniformBufferBindings = 1;
    ssaoDesc.textureBindings = 1;
    m_ssaoPipeline = m_device->CreateGraphicsPipeline(ssaoDesc);

    rhi::PipelineDesc ssaoBlurDesc = ssaoDesc;
    ssaoBlurDesc.fragmentSpirv = shaders::kSsaoBlurFragSpv;
    ssaoBlurDesc.textureBindings = 2;
    m_ssaoBlurPipeline = m_device->CreateGraphicsPipeline(ssaoBlurDesc);

    // 6. Bloom Bright & Blur pipelines
    rhi::PipelineDesc brightDesc;
    brightDesc.vertexSpirv = shaders::kFullscreenVertSpv;
    brightDesc.fragmentSpirv = shaders::kBloomBrightFragSpv;
    brightDesc.colorFormat = rhi::TextureFormat::RGBA16_FLOAT;
    brightDesc.cullMode = rhi::CullMode::None;
    brightDesc.depthTest = false;
    brightDesc.depthWrite = false;
    brightDesc.textureBindings = 1;
    m_bloomBrightPipeline = m_device->CreateGraphicsPipeline(brightDesc);

    rhi::PipelineDesc blurDesc = brightDesc;
    blurDesc.fragmentSpirv = shaders::kBloomBlurFragSpv;
    blurDesc.pushConstantSize = sizeof(forge::math::Vec2);
    m_bloomBlurPipeline = m_device->CreateGraphicsPipeline(blurDesc);

    // 7. Post-process Composite (ACES + FXAA + Bloom + SSAO + Outline)
    rhi::PipelineDesc postDesc;
    postDesc.vertexSpirv = shaders::kFullscreenVertSpv;
    postDesc.fragmentSpirv = shaders::kPostFragSpv;
    postDesc.colorFormat = m_outputFormat;
    postDesc.cullMode = rhi::CullMode::None;
    postDesc.depthTest = false;
    postDesc.depthWrite = false;
    postDesc.pushConstantSize = sizeof(PostPushConstants);
    postDesc.textureBindings = 4;
    m_postPipeline = m_device->CreateGraphicsPipeline(postDesc);

    // 8. Particle pipelines (Alpha & Additive)
    rhi::PipelineDesc partDesc;
    partDesc.vertexSpirv = shaders::kParticleVertSpv;
    partDesc.fragmentSpirv = shaders::kParticleFragSpv;
    partDesc.colorFormat = rhi::TextureFormat::RGBA16_FLOAT;
    partDesc.cullMode = rhi::CullMode::None;
    partDesc.depthTest = false;
    partDesc.depthWrite = false;
    partDesc.blendMode = rhi::BlendMode::AlphaBlend;
    partDesc.uniformBufferBindings = 1;
    partDesc.textureBindings = 2;
    partDesc.storageBufferBindings = 1;
    m_particleAlphaPipeline = m_device->CreateGraphicsPipeline(partDesc);

    partDesc.blendMode = rhi::BlendMode::Additive;
    m_particleAdditivePipeline = m_device->CreateGraphicsPipeline(partDesc);

    // 9. 2D Sprite / UI Overlay pipeline
    rhi::VertexLayout spriteLayout;
    spriteLayout.stride = sizeof(SpriteVertex);
    spriteLayout.attributes = {
        {0, static_cast<std::uint32_t>(offsetof(SpriteVertex, pos)), rhi::VertexFormat::Float2},
        {1, static_cast<std::uint32_t>(offsetof(SpriteVertex, uv)), rhi::VertexFormat::Float2},
        {2, static_cast<std::uint32_t>(offsetof(SpriteVertex, color)), rhi::VertexFormat::Float4},
    };
    rhi::PipelineDesc spriteDesc;
    spriteDesc.vertexSpirv = shaders::kSprite2DVertSpv;
    spriteDesc.fragmentSpirv = shaders::kSprite2DFragSpv;
    spriteDesc.vertexLayout = spriteLayout;
    spriteDesc.colorFormat = m_outputFormat;
    spriteDesc.cullMode = rhi::CullMode::None;
    spriteDesc.depthTest = false;
    spriteDesc.depthWrite = false;
    spriteDesc.blendMode = rhi::BlendMode::AlphaBlend;
    spriteDesc.pushConstantSize = sizeof(SpritePushConstants);
    spriteDesc.textureBindings = 1;
    m_spritePipeline = m_device->CreateGraphicsPipeline(spriteDesc);

    // Pre-populate built-in PBR procedural materials ("grid" and "metal_plate")
    UploadMaterial("grid", assets::CreateProceduralGridMaterial(256));
    UploadMaterial("metal_plate", assets::CreateProceduralMetalPlateMaterial(256));

    return m_shadowPipeline != nullptr && m_pbrPipeline != nullptr && m_postPipeline != nullptr;
}

void Renderer::Shutdown() {
    m_materialCache.clear();
    m_meshCache.clear();
    m_spritePipeline.reset();
    m_particleAdditivePipeline.reset();
    m_particleAlphaPipeline.reset();
    m_postPipeline.reset();
    m_bloomBlurPipeline.reset();
    m_bloomBrightPipeline.reset();
    m_ssaoBlurPipeline.reset();
    m_ssaoPipeline.reset();
    m_idPipeline.reset();
    m_debugLineMsaaPipeline.reset();
    m_debugLinePipeline.reset();
    m_pbrWireMsaaPipeline.reset();
    m_pbrWirePipeline.reset();
    m_pbrTranslucentMsaaPipeline.reset();
    m_pbrTranslucentPipeline.reset();
    m_pbrCutoutMsaaPipeline.reset();
    m_pbrCutoutPipeline.reset();
    m_pbrMsaaPipeline.reset();
    m_pbrPipeline.reset();
    m_skyMsaaPipeline.reset();
    m_skyPipeline.reset();
    m_shadowPipeline.reset();

    m_pickReadback.reset();
    m_debugLineVb.reset();
    m_spriteIb.reset();
    m_spriteVb.reset();
    m_boneSsbo.reset();
    m_particleSsbo.reset();
    m_particleUbo.reset();
    m_frameUbo.reset();

    m_bloomB.reset();
    m_bloomA.reset();
    m_ssaoBlurredTarget.reset();
    m_ssaoTarget.reset();
    m_idDepth.reset();
    m_idTarget.reset();
    m_msaaDepthTarget.reset();
    m_msaaHdrTarget.reset();
    m_depthTarget.reset();
    m_hdrTarget.reset();

    m_brdfLut.reset();
    m_prefilteredCubemap.reset();
    m_irradianceCubemap.reset();
    m_envCubemap.reset();

    m_particleAtlas.reset();
    m_flatNormalArrayTexture.reset();
    m_whiteArrayTexture.reset();
    m_defaultMrTexture.reset();
    m_blackTexture.reset();
    m_flatNormalTexture.reset();
    m_whiteTexture.reset();
    m_shadowAtlas.reset();
    m_device = nullptr;
}

std::shared_ptr<GpuMesh> Renderer::UploadMesh(const std::string& key, const assets::MeshData& mesh) {
    if (mesh.vertices.empty() || mesh.indices.empty()) {
        return nullptr;
    }
    auto gpu = std::make_shared<GpuMesh>();
    gpu->vertexBuffer = m_device->CreateBuffer(
        {mesh.vertices.size() * sizeof(assets::Vertex), rhi::BufferUsage::Vertex, false},
        mesh.vertices.data());
    gpu->indexBuffer = m_device->CreateBuffer(
        {mesh.indices.size() * sizeof(std::uint32_t), rhi::BufferUsage::Index, false},
        mesh.indices.data());
    gpu->indexCount = static_cast<std::uint32_t>(mesh.indices.size());
    gpu->bounds = mesh.bounds;
    gpu->hasSkin = mesh.hasSkin;
    m_meshCache[key] = gpu;
    return gpu;
}

std::shared_ptr<GpuMesh> Renderer::GetOrCreateMesh(const std::string& meshPath) {
    if (const auto it = m_meshCache.find(meshPath); it != m_meshCache.end()) {
        return it->second;
    }
    if (meshPath == "procedural:cube") {
        return UploadMesh(meshPath, assets::CreateCubeMesh());
    }
    if (meshPath == "procedural:sphere") {
        return UploadMesh(meshPath, assets::CreateSphereMesh());
    }
    if (meshPath == "procedural:plane") {
        return UploadMesh(meshPath, assets::CreatePlaneMesh(30.0f, 30.0f));
    }
    if (meshPath == "procedural:cylinder") {
        return UploadMesh(meshPath, assets::CreateCylinderMesh());
    }
    if (auto gltf = assets::LoadGltfModel(meshPath)) {
        if (gltf->material.albedoTex || gltf->material.normalTex ||
            gltf->material.metallicRoughnessTex || gltf->material.aoTex ||
            gltf->material.emissiveTex) {
            UploadMaterial(meshPath, gltf->material);
        }
        return UploadMesh(meshPath, gltf->mesh);
    }
    return nullptr;
}

std::unique_ptr<rhi::ITexture> Renderer::UploadTexture(const assets::TextureData& tex,
                                                       bool srgb,
                                                       bool generateMips,
                                                       bool magNearest,
                                                       bool renormalizeNormal) {
    if (tex.width == 0 || tex.height == 0 || tex.rgbaPixels.empty()) {
        return nullptr;
    }
    const rhi::TextureFormat fmt =
        srgb ? rhi::TextureFormat::RGBA8_SRGB : rhi::TextureFormat::RGBA8_UNORM;
    const float maxAniso = m_device->MaxAnisotropy();

    if (!generateMips || (tex.width <= 1U && tex.height <= 1U)) {
        return m_device->CreateTexture(
            {tex.width, tex.height, 1U, fmt, rhi::TextureUsage::Sampled, false, false, false,
             maxAniso, magNearest},
            tex.rgbaPixels.data());
    }

    const auto mips = assets::GenerateMipChain(tex, srgb, renormalizeNormal);
    std::vector<rhi::TextureSubresourceData> subs;
    subs.reserve(mips.size());
    for (std::uint32_t m = 0; m < mips.size(); ++m) {
        subs.push_back({mips[m].rgbaPixels.data(), m, 0U, mips[m].rgbaPixels.size()});
    }
    return m_device->CreateTextureSubresources(
        {tex.width, tex.height, static_cast<std::uint32_t>(mips.size()), fmt,
         rhi::TextureUsage::Sampled, false, false, false, maxAniso, magNearest},
        subs);
}

std::unique_ptr<rhi::ITexture> Renderer::UploadTextureArray(
    std::span<const assets::TextureData> layers,
    bool srgb,
    bool generateMips,
    bool magNearest,
    bool renormalizeNormal) {
    if (layers.empty() || layers[0].width == 0U || layers[0].height == 0U) {
        return nullptr;
    }
    const std::uint32_t baseW = layers[0].width;
    const std::uint32_t baseH = layers[0].height;
    const std::uint32_t layerCount = static_cast<std::uint32_t>(layers.size());
    const rhi::TextureFormat fmt =
        srgb ? rhi::TextureFormat::RGBA8_SRGB : rhi::TextureFormat::RGBA8_UNORM;
    const float maxAniso = m_device->MaxAnisotropy();

    std::vector<std::vector<assets::TextureData>> layerMips(layerCount);
    std::vector<rhi::TextureSubresourceData> subs;
    std::uint32_t mipCount = 1U;
    for (std::uint32_t l = 0; l < layerCount; ++l) {
        if (generateMips) {
            layerMips[l] = assets::GenerateMipChain(layers[l], srgb, renormalizeNormal);
        } else {
            layerMips[l].push_back(layers[l]);
        }
        mipCount = static_cast<std::uint32_t>(layerMips[0].size());
        for (std::uint32_t m = 0; m < layerMips[l].size(); ++m) {
            subs.push_back(
                {layerMips[l][m].rgbaPixels.data(), m, l, layerMips[l][m].rgbaPixels.size()});
        }
    }

    return m_device->CreateTextureSubresources(
        {baseW, baseH, mipCount, fmt, rhi::TextureUsage::Sampled, false, false, false, maxAniso,
         magNearest, true, layerCount},
        subs);
}

std::unique_ptr<rhi::ITexture> Renderer::UploadFontTexture(const assets::FontAtlasData& font) {
    if (font.width == 0 || font.height == 0 || font.alphaPixels.empty()) {
        return nullptr;
    }
    std::vector<std::uint8_t> rgba(font.alphaPixels.size() * 4ULL, 255);
    for (std::size_t i = 0; i < font.alphaPixels.size(); ++i) {
        rgba[i * 4ULL + 3ULL] = font.alphaPixels[i];
    }
    return m_device->CreateTexture(
        {font.width, font.height, 1U, rhi::TextureFormat::RGBA8_UNORM,
         rhi::TextureUsage::Sampled, false, false, true},
        rgba.data());
}

std::shared_ptr<GpuMaterial> Renderer::UploadMaterial(const std::string& key,
                                                      const assets::PbrMaterialAsset& mat) {
    auto gm = std::make_shared<GpuMaterial>();
    gm->baseColor = mat.baseColor;
    gm->emissiveColor = mat.emissiveColor;
    gm->metallic = mat.metallic;
    gm->roughness = mat.roughness;
    gm->alphaCutout = mat.alphaCutout;
    gm->alphaCutoff = mat.alphaCutoff;
    if (mat.albedoTex.has_value()) {
        gm->albedo = UploadTexture(*mat.albedoTex, true, true, mat.pixelArtFilter, false);
    }
    if (mat.normalTex.has_value()) {
        gm->normal = UploadTexture(*mat.normalTex, false, true, mat.pixelArtFilter, true);
    }
    if (mat.metallicRoughnessTex.has_value()) {
        gm->metallicRoughness =
            UploadTexture(*mat.metallicRoughnessTex, false, true, mat.pixelArtFilter, false);
    }
    if (mat.aoTex.has_value()) {
        gm->ao = UploadTexture(*mat.aoTex, false, true, mat.pixelArtFilter, false);
    }
    if (mat.emissiveTex.has_value()) {
        gm->emissive = UploadTexture(*mat.emissiveTex, true, true, mat.pixelArtFilter, false);
    }
    if (!mat.albedoArray.empty()) {
        gm->albedoArray =
            UploadTextureArray(mat.albedoArray, true, true, mat.pixelArtFilter, false);
        gm->useTileArray = (gm->albedoArray != nullptr);
    }
    if (!mat.normalArray.empty()) {
        gm->normalArray =
            UploadTextureArray(mat.normalArray, false, true, mat.pixelArtFilter, true);
    }
    m_materialCache[key] = gm;
    return gm;
}

std::shared_ptr<GpuMaterial> Renderer::GetOrCreateMaterial(const std::string& key) {
    if (const auto it = m_materialCache.find(key); it != m_materialCache.end()) {
        return it->second;
    }
    return nullptr;
}

GpuMaterial* Renderer::ResolveMaterial(const std::string& key) {
    if (key.empty() || key == "default") {
        return nullptr;
    }
    if (const auto it = m_materialCache.find(key); it != m_materialCache.end()) {
        return it->second.get();
    }
    return nullptr;
}

void Renderer::SetBoneMatrices(const std::vector<forge::math::Mat4>& bones) {
    if (bones.empty() || m_boneSsbo == nullptr) {
        return;
    }
    const std::size_t count = std::min<std::size_t>(bones.size(), 128);
    m_boneSsbo->Update(bones.data(), count * sizeof(forge::math::Mat4), 0);
}

void Renderer::EnsureRenderTargets(std::uint32_t width, std::uint32_t height) {
    if (m_hdrTarget != nullptr && m_rtWidth == width && m_rtHeight == height) {
        return;
    }
    m_rtWidth = width;
    m_rtHeight = height;

    m_hdrTarget = m_device->CreateTexture(
        {width, height, 1, rhi::TextureFormat::RGBA16_FLOAT,
         rhi::TextureUsage::ColorAttachment | rhi::TextureUsage::Sampled, false, true});
    m_depthTarget = m_device->CreateTexture(
        {width, height, 1, rhi::TextureFormat::D32_FLOAT,
         rhi::TextureUsage::DepthStencilAttachment | rhi::TextureUsage::Sampled, false, true, true});
    if (m_maxMsaaSamples > 1U) {
        m_msaaHdrTarget = m_device->CreateTexture(
            {width, height, 1, rhi::TextureFormat::RGBA16_FLOAT,
             rhi::TextureUsage::ColorAttachment, false, true, false, 1.0f, false, false, 1U,
             m_maxMsaaSamples});
        m_msaaDepthTarget = m_device->CreateTexture(
            {width, height, 1, rhi::TextureFormat::D32_FLOAT,
             rhi::TextureUsage::DepthStencilAttachment, false, true, true, 1.0f, false, false, 1U,
             m_maxMsaaSamples});
    }
    m_idTarget = m_device->CreateTexture(
        {width, height, 1, rhi::TextureFormat::RGBA8_UNORM,
         rhi::TextureUsage::ColorAttachment | rhi::TextureUsage::Sampled |
             rhi::TextureUsage::TransferSrc,
         false, true, true});
    m_idDepth = m_device->CreateTexture(
        {width, height, 1, rhi::TextureFormat::D32_FLOAT,
         rhi::TextureUsage::DepthStencilAttachment | rhi::TextureUsage::Sampled, false, true, true});

    const std::uint32_t halfW = std::max(1U, width / 2U);
    const std::uint32_t halfH = std::max(1U, height / 2U);
    m_ssaoTarget = m_device->CreateTexture(
        {halfW, halfH, 1, rhi::TextureFormat::RGBA8_UNORM,
         rhi::TextureUsage::ColorAttachment | rhi::TextureUsage::Sampled, false, true});
    m_ssaoBlurredTarget = m_device->CreateTexture(
        {halfW, halfH, 1, rhi::TextureFormat::RGBA8_UNORM,
         rhi::TextureUsage::ColorAttachment | rhi::TextureUsage::Sampled, false, true});
    m_bloomA = m_device->CreateTexture(
        {halfW, halfH, 1, rhi::TextureFormat::RGBA16_FLOAT,
         rhi::TextureUsage::ColorAttachment | rhi::TextureUsage::Sampled, false, true});
    m_bloomB = m_device->CreateTexture(
        {halfW, halfH, 1, rhi::TextureFormat::RGBA16_FLOAT,
         rhi::TextureUsage::ColorAttachment | rhi::TextureUsage::Sampled, false, true});
}

void Renderer::RenderScene(rhi::ICommandList* cmd,
                           rhi::ISwapchain* swapchain,
                           rhi::ITexture* offscreenColor,
                           std::uint32_t width,
                           std::uint32_t height,
                           const forge::ecs::Registry& registry,
                           const RenderCamera* cameraOverride,
                           const RenderSettings& settings,
                           const ParticleRenderBatch* particles,
                           const SpriteBatch2D* overlay2D) {
    if (cmd == nullptr || width == 0 || height == 0) {
        return;
    }
    EnsureRenderTargets(width, height);

    RenderSettings effective = settings;
    if (!m_debugOverlayCapable) {
        effective.debugView = DebugViewMode::None;
        effective.debugWireframe = false;
        effective.debugChunkBorders = false;
        effective.debugBoundingBoxes = false;
    }

    FrameUboData ubo{};
    ubo.exposure = effective.exposure;
    ubo.bloomIntensity = effective.enableBloom ? effective.bloomIntensity : 0.0f;
    ubo.fogColorDensity = forge::math::Vec4(effective.fogColor, effective.fogDensity);
    ubo.debugParams = {static_cast<float>(effective.debugView), effective.debugAtlasCols,
                       effective.debugAtlasRows, effective.debugChunkSize};

    forge::math::Vec3 camPos{0.0f, 3.0f, 7.0f};
    forge::math::Mat4 view = glm::lookAt(camPos, {0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f});
    const float aspect = static_cast<float>(width) / static_cast<float>(height);
    float nearClip = 0.08f;
    float farClip = 250.0f;
    forge::math::Mat4 proj = forge::math::PerspectiveReversedZ(
        forge::math::Radians(effective.cameraFovDeg), aspect, nearClip, farClip);

    if (cameraOverride != nullptr) {
        camPos = cameraOverride->position;
        view = cameraOverride->view;
        proj = cameraOverride->proj;
        nearClip = cameraOverride->nearClip;
        farClip = cameraOverride->farClip;
    } else {
        auto camView = registry.View<forge::math::Transform, assets::CameraComponent>();
        for (auto [entity, tr, cam] : camView.each()) {
            if (cam.primary) {
                const forge::math::Mat4 worldM = assets::ComputeWorldMatrix(registry, entity);
                camPos = forge::math::Vec3(worldM[3]);
                const forge::math::Vec3 fwd =
                    glm::normalize(forge::math::Vec3(worldM * forge::math::Vec4(0, 0, -1, 0)));
                const forge::math::Vec3 up =
                    glm::normalize(forge::math::Vec3(worldM * forge::math::Vec4(0, 1, 0, 0)));
                view = glm::lookAt(camPos, camPos + fwd, up);
                nearClip = cam.nearClip;
                farClip = cam.farClip;
                proj = forge::math::PerspectiveReversedZ(
                    forge::math::Radians(cam.fovDegrees), aspect, nearClip, farClip);
                break;
            }
        }
    }

    ubo.view = view;
    ubo.viewProj = proj * view;
    ubo.invViewProj = glm::inverse(ubo.viewProj);
    ubo.cameraPos = forge::math::Vec4(camPos, 1.0f);
    ubo.clipParams = {nearClip, farClip, 0.0f, 0.0f};

    // Lights (Directional + Spot + up to 16 Point Lights)
    forge::math::Vec3 dirDir{-0.45f, -0.78f, -0.42f};
    bool hasSpot = false;
    auto lightView = registry.View<forge::math::Transform, assets::LightComponent>();
    for (auto [entity, tr, light] : lightView.each()) {
        const forge::math::Mat4 worldM = assets::ComputeWorldMatrix(registry, entity);
        const forge::math::Vec3 worldPos = forge::math::Vec3(worldM[3]);
        const forge::math::Vec3 worldFwd =
            glm::normalize(forge::math::Vec3(worldM * forge::math::Vec4(0, 0, -1, 0)));

        if (light.type == assets::LightType::Directional) {
            dirDir = worldFwd;
            ubo.dirLightDir = forge::math::Vec4(dirDir, light.intensity);
            ubo.dirLightColor = forge::math::Vec4(light.color, 1.0f);
        } else if (light.type == assets::LightType::Spot && !hasSpot) {
            hasSpot = true;
            ubo.spotLightPosRange = forge::math::Vec4(worldPos, light.range);
            ubo.spotLightDirCos = forge::math::Vec4(worldFwd, 1.0f);
            ubo.spotLightColorInt = forge::math::Vec4(light.color, light.intensity);
            ubo.spotAngles = {std::cos(forge::math::Radians(light.innerConeDeg)),
                              std::cos(forge::math::Radians(light.outerConeDeg)), 0.0f, 0.0f};
            forge::math::Mat4 sProj = glm::perspective(
                forge::math::Radians(light.outerConeDeg * 2.0f), 1.0f, 0.2f, light.range);
            sProj[1][1] *= -1.0f;
            const forge::math::Vec3 sUp =
                std::abs(worldFwd.y) > 0.98f ? forge::math::Vec3(0, 0, 1) : forge::math::Vec3(0, 1, 0);
            ubo.spotLightSpace = sProj * glm::lookAt(worldPos, worldPos + worldFwd, sUp);
        } else if (ubo.pointLightCount < 16) {
            const std::uint32_t idx = ubo.pointLightCount++;
            ubo.pointPosRadius[idx] = forge::math::Vec4(worldPos, light.range);
            ubo.pointColorIntensity[idx] = forge::math::Vec4(light.color, light.intensity);
        }
    }

    // 3 CSM Cascades centered in front of camera
    const forge::math::Mat4 invView = glm::inverse(view);
    const forge::math::Vec3 camFwd =
        glm::normalize(forge::math::Vec3(invView * forge::math::Vec4(0, 0, -1, 0)));
    ubo.cascadeLightSpace[0] = ComputeCascadeMatrix(camPos + camFwd * 5.0f, dirDir, 10.0f);
    ubo.cascadeLightSpace[1] = ComputeCascadeMatrix(camPos + camFwd * 18.0f, dirDir, 24.0f);
    ubo.cascadeLightSpace[2] = ComputeCascadeMatrix(camPos + camFwd * 45.0f, dirDir, 55.0f);

    m_frameUbo->Update(&ubo, sizeof(ubo), 0);

    auto meshView = registry.View<forge::math::Transform, assets::MeshRendererComponent>();

    // Pass 1: 2x2 Shadow Atlas (3 CSM Cascades + 1 Spot Light Shadow)
    cmd->BeginRenderPass(nullptr, nullptr, m_shadowAtlas.get(), {0, 0, 0, 1, 1.0f});
    if (settings.enableShadows) {
        cmd->BindPipeline(m_shadowPipeline.get());
        cmd->BindStorageBuffer(0, m_boneSsbo.get());

        struct CascadeVp {
            std::uint32_t x, y;
            const forge::math::Mat4* mat;
            bool active;
        };
        const CascadeVp quadrants[4] = {
            {0, 0, &ubo.cascadeLightSpace[0], true},
            {kShadowQuadSize, 0, &ubo.cascadeLightSpace[1], true},
            {0, kShadowQuadSize, &ubo.cascadeLightSpace[2], true},
            {kShadowQuadSize, kShadowQuadSize, &ubo.spotLightSpace, hasSpot},
        };

        for (const auto& q : quadrants) {
            if (!q.active) {
                continue;
            }
            cmd->SetViewport(static_cast<float>(q.x), static_cast<float>(q.y),
                             static_cast<float>(kShadowQuadSize),
                             static_cast<float>(kShadowQuadSize));
            cmd->SetScissor(static_cast<std::int32_t>(q.x), static_cast<std::int32_t>(q.y),
                            kShadowQuadSize, kShadowQuadSize);

            for (auto [entity, tr, mr] : meshView.each()) {
                if (!mr.castShadow || !mr.visible) {
                    continue;
                }
                GpuMaterial* mat = ResolveMaterial(mr.materialPreset);
                if (mat == nullptr) {
                    mat = ResolveMaterial(mr.meshPath);
                }
                const float effAlpha = mr.baseColor.a * (mat ? mat->baseColor.a : 1.0f);
                if (effAlpha < 0.995f) {
                    continue; // Translucent water/glass does not cast opaque shadows
                }
                auto gpuMesh = GetOrCreateMesh(mr.meshPath);
                if (gpuMesh == nullptr) {
                    continue;
                }
                const forge::math::Mat4 worldM = assets::ComputeWorldMatrix(registry, entity);
                ShadowPushConstants spc{(*q.mat) * worldM, gpuMesh->hasSkin ? 1U : 0U};
                cmd->PushConstants(rhi::ShaderStage::Vertex, 0, sizeof(spc), &spc);
                cmd->BindVertexBuffer(gpuMesh->vertexBuffer.get());
                cmd->BindIndexBuffer(gpuMesh->indexBuffer.get());
                cmd->DrawIndexed(gpuMesh->indexCount);
            }
        }
    }
    cmd->EndRenderPass();

    // Pass 2: Main HDR Scene (PBR + IBL + CSM + Skybox, with 4x MSAA Resolve on desktop)
    const bool useMsaa =
        effective.enableMsaa && m_maxMsaaSamples > 1U && m_msaaHdrTarget != nullptr &&
        m_msaaDepthTarget != nullptr && m_pbrMsaaPipeline != nullptr;
    cmd->BeginRenderPass(
        nullptr, useMsaa ? m_msaaHdrTarget.get() : m_hdrTarget.get(),
        useMsaa ? m_msaaDepthTarget.get() : m_depthTarget.get(),
        {0.05f, 0.07f, 0.11f, 1.0f, 0.0f}, false, useMsaa ? m_hdrTarget.get() : nullptr);
    cmd->SetViewport(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    cmd->SetScissor(0, 0, width, height);

    const bool onlyWire = (effective.debugView == DebugViewMode::Wireframe);
    rhi::IPipeline* opaquePipe = useMsaa ? m_pbrMsaaPipeline.get() : m_pbrPipeline.get();
    rhi::IPipeline* cutoutPipe = useMsaa ? m_pbrCutoutMsaaPipeline.get() : m_pbrCutoutPipeline.get();
    rhi::IPipeline* translucentPipe =
        useMsaa ? m_pbrTranslucentMsaaPipeline.get() : m_pbrTranslucentPipeline.get();
    rhi::IPipeline* wirePipe = useMsaa ? m_pbrWireMsaaPipeline.get() : m_pbrWirePipeline.get();
    rhi::IPipeline* activePipe =
        (onlyWire && m_device->SupportsWireframe() && wirePipe != nullptr) ? wirePipe : opaquePipe;
    rhi::IPipeline* boundPipe = activePipe;
    cmd->BindPipeline(boundPipe);
    cmd->BindUniformBuffer(0, m_frameUbo.get());
    cmd->BindStorageBuffer(0, m_boneSsbo.get());

    struct TranslucentDrawItem {
        forge::ecs::Entity entity{forge::ecs::kNullEntity};
        std::shared_ptr<GpuMesh> mesh;
        GpuMaterial* mat{nullptr};
        forge::math::Mat4 worldM{1.0f};
        float effMetallic{0.0f};
        float effRoughness{0.5f};
        forge::math::Vec4 baseColor{1.0f};
        forge::math::Vec3 emissiveColor{0.0f};
        float aoStrength{1.0f};
        float uvScale{1.0f};
        float distSq{0.0f};
    };
    std::vector<TranslucentDrawItem> translucentItems;

    auto bindMaterialTextures = [&](GpuMaterial* mat) {
        cmd->BindTexture(0, m_shadowAtlas.get());
        cmd->BindTexture(1, (mat && mat->albedo) ? mat->albedo.get() : m_whiteTexture.get());
        cmd->BindTexture(2, (mat && mat->normal) ? mat->normal.get() : m_flatNormalTexture.get());
        cmd->BindTexture(3, (mat && mat->metallicRoughness) ? mat->metallicRoughness.get()
                                                            : m_defaultMrTexture.get());
        cmd->BindTexture(4, (mat && mat->ao) ? mat->ao.get() : m_whiteTexture.get());
        cmd->BindTexture(5, (mat && mat->emissive) ? mat->emissive.get() : m_blackTexture.get());
        cmd->BindTexture(6, m_irradianceCubemap.get());
        cmd->BindTexture(7, m_prefilteredCubemap.get());
        cmd->BindTexture(8, m_brdfLut.get());
        cmd->BindTexture(
            9, (mat && mat->albedoArray) ? mat->albedoArray.get() : m_whiteArrayTexture.get());
        cmd->BindTexture(10, (mat && mat->normalArray) ? mat->normalArray.get()
                                                       : m_flatNormalArrayTexture.get());
    };

    for (auto [entity, tr, mr] : meshView.each()) {
        if (!mr.visible) {
            continue;
        }
        auto gpuMesh = GetOrCreateMesh(mr.meshPath);
        if (gpuMesh == nullptr) {
            continue;
        }
        GpuMaterial* mat = ResolveMaterial(mr.materialPreset);
        if (mat == nullptr) {
            mat = ResolveMaterial(mr.meshPath);
        }

        const forge::math::Mat4 worldM = assets::ComputeWorldMatrix(registry, entity);
        const bool isDefaultMrScalars = (mr.metallic == 0.1f && mr.roughness == 0.45f);
        const float effMetallic =
            (mat != nullptr && (mat->metallicRoughness != nullptr || isDefaultMrScalars))
                ? mat->metallic
                : mr.metallic;
        const float effRoughness =
            (mat != nullptr && (mat->metallicRoughness != nullptr || isDefaultMrScalars))
                ? mat->roughness
                : mr.roughness;
        const forge::math::Vec4 combinedColor =
            mr.baseColor * (mat ? mat->baseColor : forge::math::Vec4(1.0f));
        const forge::math::Vec3 combinedEmissive =
            mr.emissiveColor + (mat ? mat->emissiveColor : forge::math::Vec3(0.0f));

        if (!onlyWire && combinedColor.a < 0.995f && translucentPipe != nullptr) {
            const forge::math::Vec3 worldCenter =
                forge::math::Vec3(worldM * forge::math::Vec4(gpuMesh->bounds.Center(), 1.0f));
            const forge::math::Vec3 d = worldCenter - camPos;
            translucentItems.push_back(TranslucentDrawItem{
                entity,
                gpuMesh,
                mat,
                worldM,
                effMetallic,
                effRoughness,
                combinedColor,
                combinedEmissive,
                mr.aoStrength,
                mr.uvScale,
                glm::dot(d, d),
            });
            continue;
        }

        const bool useCutout = (mat != nullptr && mat->alphaCutout && !onlyWire);
        rhi::IPipeline* desiredPipe = useCutout && cutoutPipe != nullptr ? cutoutPipe : activePipe;
        if (desiredPipe != boundPipe) {
            boundPipe = desiredPipe;
            cmd->BindPipeline(boundPipe);
            cmd->BindUniformBuffer(0, m_frameUbo.get());
            cmd->BindStorageBuffer(0, m_boneSsbo.get());
        }

        bindMaterialTextures(mat);

        const std::uint32_t encodedId = static_cast<std::uint32_t>(entt::to_integral(entity)) + 1U;
        std::uint32_t flags = 0U;
        if (gpuMesh->hasSkin) flags |= 1U;
        if (mat && mat->useTileArray) flags |= 2U;
        if (useCutout) {
            flags |= 4U;
            if (useMsaa) flags |= 8U;
        }

        PbrPushConstants pc{};
        pc.model = worldM;
        pc.baseColor = combinedColor;
        pc.emissiveAndAo = forge::math::Vec4(combinedEmissive, mr.aoStrength);
        pc.pbrParams = {effMetallic, effRoughness, mr.uvScale,
                        mat ? mat->alphaCutoff : 0.5f};
        pc.drawMeta = {encodedId, flags, 0U, 0U};

        cmd->PushConstants(rhi::ShaderStage::Vertex, 0, sizeof(pc), &pc);
        cmd->BindVertexBuffer(gpuMesh->vertexBuffer.get());
        cmd->BindIndexBuffer(gpuMesh->indexBuffer.get());
        cmd->DrawIndexed(gpuMesh->indexCount);
    }

    if (effective.debugWireframe && !onlyWire && m_device->SupportsWireframe() &&
        wirePipe != nullptr) {
        ubo.debugParams.x = 1.0f;
        m_frameUbo->Update(&ubo, sizeof(ubo), 0);
        cmd->BindPipeline(wirePipe);
        cmd->BindUniformBuffer(0, m_frameUbo.get());
        cmd->BindStorageBuffer(0, m_boneSsbo.get());
        for (auto [entity, tr, mr] : meshView.each()) {
            if (!mr.visible) continue;
            auto gpuMesh = GetOrCreateMesh(mr.meshPath);
            if (gpuMesh == nullptr) continue;
            PbrPushConstants pc{};
            pc.model = assets::ComputeWorldMatrix(registry, entity);
            pc.drawMeta[1] = gpuMesh->hasSkin ? 1U : 0U;
            cmd->PushConstants(rhi::ShaderStage::Vertex, 0, sizeof(pc), &pc);
            cmd->BindVertexBuffer(gpuMesh->vertexBuffer.get());
            cmd->BindIndexBuffer(gpuMesh->indexBuffer.get());
            cmd->DrawIndexed(gpuMesh->indexCount);
        }
        ubo.debugParams.x = static_cast<float>(effective.debugView);
        m_frameUbo->Update(&ubo, sizeof(ubo), 0);
    }

    // Draw procedural HDR Skybox at Reversed-Z depth == 0.0
    cmd->BindPipeline((useMsaa && m_skyMsaaPipeline != nullptr) ? m_skyMsaaPipeline.get()
                                                               : m_skyPipeline.get());
    cmd->BindUniformBuffer(0, m_frameUbo.get());
    cmd->BindTexture(0, m_envCubemap.get());
    cmd->Draw(3);

    // Draw sorted translucent meshes after opaque & sky (back-to-front)
    if (!translucentItems.empty() && translucentPipe != nullptr) {
        std::sort(translucentItems.begin(), translucentItems.end(),
                  [](const TranslucentDrawItem& a, const TranslucentDrawItem& b) {
                      return a.distSq > b.distSq;
                  });
        cmd->BindPipeline(translucentPipe);
        cmd->BindUniformBuffer(0, m_frameUbo.get());
        cmd->BindStorageBuffer(0, m_boneSsbo.get());
        for (const auto& item : translucentItems) {
            bindMaterialTextures(item.mat);
            std::uint32_t flags = 0U;
            if (item.mesh->hasSkin) flags |= 1U;
            if (item.mat && item.mat->useTileArray) flags |= 2U;
            PbrPushConstants pc{};
            pc.model = item.worldM;
            pc.baseColor = item.baseColor;
            pc.emissiveAndAo = forge::math::Vec4(item.emissiveColor, item.aoStrength);
            pc.pbrParams = {item.effMetallic, item.effRoughness, item.uvScale,
                            item.mat ? item.mat->alphaCutoff : 0.5f};
            pc.drawMeta = {static_cast<std::uint32_t>(entt::to_integral(item.entity)) + 1U, flags,
                           0U, 0U};
            cmd->PushConstants(rhi::ShaderStage::Vertex, 0, sizeof(pc), &pc);
            cmd->BindVertexBuffer(item.mesh->vertexBuffer.get());
            cmd->BindIndexBuffer(item.mesh->indexBuffer.get());
            cmd->DrawIndexed(item.mesh->indexCount);
        }
    }

    // Debug Line Overlays (Chunk Borders & Entity Bounding Boxes — gated by m_debugOverlayCapable)
    const bool showChunks =
        effective.debugChunkBorders || effective.debugView == DebugViewMode::ChunkBorders;
    const bool showBounds =
        effective.debugBoundingBoxes || effective.debugView == DebugViewMode::BoundingBoxes;
    rhi::IPipeline* dbgLinePipe =
        (useMsaa && m_debugLineMsaaPipeline != nullptr) ? m_debugLineMsaaPipeline.get()
                                                        : m_debugLinePipeline.get();
    if ((showChunks || showBounds) && dbgLinePipe != nullptr && m_debugLineVb != nullptr) {
        std::vector<DebugLineVertex> lineVerts;
        auto pushLine = [&](const forge::math::Vec3& a, const forge::math::Vec3& b,
                            const forge::math::Vec4& col) {
            if (lineVerts.size() + 2 <= kMaxDebugLineVerts) {
                lineVerts.push_back({a, col});
                lineVerts.push_back({b, col});
            }
        };

        if (showChunks) {
            const float cs = std::max(4.0f, effective.debugChunkSize);
            const int pcx = static_cast<int>(std::floor(camPos.x / cs));
            const int pcz = static_cast<int>(std::floor(camPos.z / cs));
            const forge::math::Vec4 yellow{1.0f, 0.92f, 0.10f, 1.0f};
            const forge::math::Vec4 cyan{0.10f, 0.90f, 1.0f, 1.0f};
            for (int dz = -3; dz <= 4; ++dz) {
                for (int dx = -3; dx <= 4; ++dx) {
                    const float x = static_cast<float>(pcx + dx) * cs;
                    const float z = static_cast<float>(pcz + dz) * cs;
                    pushLine({x, 0.0f, z}, {x, 64.0f, z}, yellow);
                    if (dx < 4) {
                        for (int y = 0; y <= 64; y += 16) {
                            pushLine({x, static_cast<float>(y), z},
                                     {x + cs, static_cast<float>(y), z}, cyan);
                        }
                    }
                    if (dz < 4) {
                        for (int y = 0; y <= 64; y += 16) {
                            pushLine({x, static_cast<float>(y), z},
                                     {x, static_cast<float>(y), z + cs}, cyan);
                        }
                    }
                }
            }
        }

        if (showBounds) {
            const forge::math::Vec4 green{0.20f, 1.0f, 0.35f, 1.0f};
            for (auto [entity, tr, mr] : meshView.each()) {
                if (!mr.visible) continue;
                auto gpuMesh = GetOrCreateMesh(mr.meshPath);
                if (gpuMesh == nullptr) continue;
                const auto& mn = gpuMesh->bounds.min;
                const auto& mx = gpuMesh->bounds.max;
                if (glm::length(mx - mn) < 0.001f) continue;
                const forge::math::Mat4 worldM = assets::ComputeWorldMatrix(registry, entity);
                forge::math::Vec3 c[8]{
                    {mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z},
                    {mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z},
                };
                for (int ci = 0; ci < 8; ++ci) {
                    c[ci] = forge::math::Vec3(worldM * forge::math::Vec4(c[ci], 1.0f));
                }
                const int edges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
                                          {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
                for (const auto& e : edges) {
                    pushLine(c[e[0]], c[e[1]], green);
                }
            }
        }

        if (!lineVerts.empty()) {
            m_debugLineVb->Update(lineVerts.data(), lineVerts.size() * sizeof(DebugLineVertex), 0);
            cmd->BindPipeline(dbgLinePipe);
            cmd->PushConstants(rhi::ShaderStage::Vertex, 0, sizeof(ubo.viewProj), &ubo.viewProj);
            cmd->BindVertexBuffer(m_debugLineVb.get());
            cmd->Draw(static_cast<std::uint32_t>(lineVerts.size()));
        }
    }
    cmd->EndRenderPass();

    // Pass 3: Entity ID + 1x Reversed-Z Scene Depth (populates picking + 1x depth for Particles/SSAO)
    cmd->BeginRenderPass(nullptr, m_idTarget.get(), m_idDepth.get(), {0, 0, 0, 1, 0.0f});
    cmd->SetViewport(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    cmd->SetScissor(0, 0, width, height);
    cmd->BindPipeline(m_idPipeline.get());
    cmd->BindUniformBuffer(0, m_frameUbo.get());
    cmd->BindStorageBuffer(0, m_boneSsbo.get());
    for (auto [entity, tr, mr] : meshView.each()) {
        if (!mr.visible) {
            continue;
        }
        GpuMaterial* mat = ResolveMaterial(mr.materialPreset);
        if (mat == nullptr) {
            mat = ResolveMaterial(mr.meshPath);
        }
        const float effAlpha = mr.baseColor.a * (mat ? mat->baseColor.a : 1.0f);
        if (effAlpha < 0.995f) {
            continue;
        }
        auto gpuMesh = GetOrCreateMesh(mr.meshPath);
        if (gpuMesh == nullptr) {
            continue;
        }
        PbrPushConstants pc{};
        pc.model = assets::ComputeWorldMatrix(registry, entity);
        pc.drawMeta = {static_cast<std::uint32_t>(entt::to_integral(entity)) + 1U,
                       gpuMesh->hasSkin ? 1U : 0U, 0U, 0U};
        cmd->PushConstants(rhi::ShaderStage::Vertex, 0, sizeof(pc), &pc);
        cmd->BindVertexBuffer(gpuMesh->vertexBuffer.get());
        cmd->BindIndexBuffer(gpuMesh->indexBuffer.get());
        cmd->DrawIndexed(gpuMesh->indexCount);
    }
    cmd->EndRenderPass();

    rhi::ITexture* sceneDepth1x = useMsaa ? m_idDepth.get() : m_depthTarget.get();

    // Pass 2b: Instanced Soft Particles into HDR target (loadColor = true)
    if (particles != nullptr &&
        (!particles->alphaInstances.empty() || !particles->additiveInstances.empty())) {
        ParticleUboData pUbo;
        pUbo.viewProj = ubo.viewProj;
        pUbo.camRight = {invView[0][0], invView[0][1], invView[0][2], 0.0f};
        pUbo.camUp = {invView[1][0], invView[1][1], invView[1][2], 0.0f};
        pUbo.nearFarViewport = {nearClip, farClip, 1.0f / static_cast<float>(width),
                                1.0f / static_cast<float>(height)};
        m_particleUbo->Update(&pUbo, sizeof(pUbo), 0);

        const std::size_t alphaCount =
            std::min<std::size_t>(particles->alphaInstances.size(), kMaxParticles);
        const std::size_t addCount =
            std::min<std::size_t>(particles->additiveInstances.size(), kMaxParticles - alphaCount);
        if (alphaCount > 0) {
            m_particleSsbo->Update(particles->alphaInstances.data(),
                                   alphaCount * sizeof(ParticleGpuInstance), 0);
        }
        if (addCount > 0) {
            m_particleSsbo->Update(particles->additiveInstances.data(),
                                   addCount * sizeof(ParticleGpuInstance),
                                   alphaCount * sizeof(ParticleGpuInstance));
        }

        cmd->BeginRenderPass(nullptr, m_hdrTarget.get(), nullptr, {}, true);
        cmd->SetViewport(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
        cmd->SetScissor(0, 0, width, height);

        if (alphaCount > 0) {
            cmd->BindPipeline(m_particleAlphaPipeline.get());
            cmd->BindUniformBuffer(0, m_particleUbo.get());
            cmd->BindTexture(0, m_particleAtlas.get());
            cmd->BindTexture(1, sceneDepth1x);
            cmd->BindStorageBuffer(0, m_particleSsbo.get());
            cmd->Draw(6, static_cast<std::uint32_t>(alphaCount), 0, 0);
        }
        if (addCount > 0) {
            cmd->BindPipeline(m_particleAdditivePipeline.get());
            cmd->BindUniformBuffer(0, m_particleUbo.get());
            cmd->BindTexture(0, m_particleAtlas.get());
            cmd->BindTexture(1, sceneDepth1x);
            cmd->BindStorageBuffer(0, m_particleSsbo.get());
            cmd->Draw(6, static_cast<std::uint32_t>(addCount), 0,
                      static_cast<std::uint32_t>(alphaCount));
        }
        cmd->EndRenderPass();
    }

    // Pass 4 + 4b: Half-Res SSAO + Depth-Aware Bilateral Blur
    const std::uint32_t halfW = std::max(1U, width / 2U);
    const std::uint32_t halfH = std::max(1U, height / 2U);
    cmd->BeginRenderPass(nullptr, m_ssaoTarget.get(), nullptr, {1.0f, 1.0f, 1.0f, 1.0f, 1.0f});
    if (effective.enableSsao) {
        cmd->SetViewport(0.0f, 0.0f, static_cast<float>(halfW), static_cast<float>(halfH));
        cmd->SetScissor(0, 0, halfW, halfH);
        cmd->BindPipeline(m_ssaoPipeline.get());
        cmd->BindUniformBuffer(0, m_frameUbo.get());
        cmd->BindTexture(0, sceneDepth1x);
        cmd->Draw(3);
    }
    cmd->EndRenderPass();

    cmd->BeginRenderPass(nullptr, m_ssaoBlurredTarget.get(), nullptr, {1.0f, 1.0f, 1.0f, 1.0f, 1.0f});
    if (effective.enableSsao && m_ssaoBlurPipeline != nullptr) {
        cmd->SetViewport(0.0f, 0.0f, static_cast<float>(halfW), static_cast<float>(halfH));
        cmd->SetScissor(0, 0, halfW, halfH);
        cmd->BindPipeline(m_ssaoBlurPipeline.get());
        cmd->BindUniformBuffer(0, m_frameUbo.get());
        cmd->BindTexture(0, m_ssaoTarget.get());
        cmd->BindTexture(1, sceneDepth1x);
        cmd->Draw(3);
    }
    cmd->EndRenderPass();

    // Pass 5: Half-Res Bloom Bright + Separable Blur
    cmd->BeginRenderPass(nullptr, m_bloomA.get(), nullptr, {0, 0, 0, 1, 1.0f});
    if (effective.enableBloom) {
        cmd->SetViewport(0.0f, 0.0f, static_cast<float>(halfW), static_cast<float>(halfH));
        cmd->SetScissor(0, 0, halfW, halfH);
        cmd->BindPipeline(m_bloomBrightPipeline.get());
        cmd->BindTexture(0, m_hdrTarget.get());
        cmd->Draw(3);
    }
    cmd->EndRenderPass();

    if (effective.enableBloom) {
        const forge::math::Vec2 horiz{1.0f, 0.0f};
        cmd->BeginRenderPass(nullptr, m_bloomB.get(), nullptr, {0, 0, 0, 1, 1.0f});
        cmd->SetViewport(0.0f, 0.0f, static_cast<float>(halfW), static_cast<float>(halfH));
        cmd->SetScissor(0, 0, halfW, halfH);
        cmd->BindPipeline(m_bloomBlurPipeline.get());
        cmd->BindTexture(0, m_bloomA.get());
        cmd->PushConstants(rhi::ShaderStage::Fragment, 0, sizeof(horiz), &horiz);
        cmd->Draw(3);
        cmd->EndRenderPass();

        const forge::math::Vec2 vert{0.0f, 1.0f};
        cmd->BeginRenderPass(nullptr, m_bloomA.get(), nullptr, {0, 0, 0, 1, 1.0f});
        cmd->SetViewport(0.0f, 0.0f, static_cast<float>(halfW), static_cast<float>(halfH));
        cmd->SetScissor(0, 0, halfW, halfH);
        cmd->BindPipeline(m_bloomBlurPipeline.get());
        cmd->BindTexture(0, m_bloomB.get());
        cmd->PushConstants(rhi::ShaderStage::Fragment, 0, sizeof(vert), &vert);
        cmd->Draw(3);
        cmd->EndRenderPass();
    }

    // Pass 6: Post-Process Composite (ACES + FXAA + SSAO + Bloom + Outline + 2D UI Overlay)
    cmd->BeginRenderPass(swapchain, offscreenColor, nullptr, {0, 0, 0, 1, 1.0f});
    cmd->SetViewport(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    cmd->SetScissor(0, 0, width, height);

    const rhi::TextureFormat targetFmt =
        offscreenColor != nullptr ? offscreenColor->GetFormat()
                                  : (swapchain != nullptr ? swapchain->GetFormat() : m_outputFormat);
    const bool isSrgbTarget = (targetFmt == rhi::TextureFormat::BGRA8_SRGB ||
                               targetFmt == rhi::TextureFormat::RGBA8_SRGB);

    float debugBypass = 0.0f;
    if (effective.debugView == DebugViewMode::AoOnly) {
        debugBypass = 2.0f;
    } else if (effective.debugView == DebugViewMode::UvVisualization ||
               effective.debugView == DebugViewMode::Normals ||
               effective.debugView == DebugViewMode::LightValues ||
               effective.debugView == DebugViewMode::AtlasTileIndex ||
               effective.debugView == DebugViewMode::Depth) {
        debugBypass = 1.0f;
    }
    const bool runFxaa = effective.enableFxaa && !useMsaa;
    PostPushConstants postPc{
        effective.selectedEntityId,
        effective.exposure,
        effective.enableBloom ? effective.bloomIntensity : 0.0f,
        effective.enableSsao ? effective.ssaoStrength : 0.0f,
        isSrgbTarget ? 0.0f : 1.0f,
        debugBypass,
        effective.brightness,
        effective.gamma,
        runFxaa ? 1.0f : 0.0f,
    };
    cmd->BindPipeline(m_postPipeline.get());
    cmd->BindTexture(0, m_hdrTarget.get());
    cmd->BindTexture(1, m_ssaoBlurredTarget.get());
    cmd->BindTexture(2, m_bloomA.get());
    cmd->BindTexture(3, m_idTarget.get());
    cmd->PushConstants(rhi::ShaderStage::Fragment, 0, sizeof(postPc), &postPc);
    cmd->Draw(3);

    if (overlay2D != nullptr && !overlay2D->Indices().empty()) {
        const auto& verts = overlay2D->Vertices();
        const auto& idxs = overlay2D->Indices();
        const std::size_t maxVerts = static_cast<std::size_t>(kMaxSpriteQuads) * 4ULL;
        const std::size_t maxIdxs = static_cast<std::size_t>(kMaxSpriteQuads) * 6ULL;
        const std::size_t vertCount = std::min(verts.size(), maxVerts);
        const std::size_t idxCount = std::min(idxs.size(), maxIdxs);
        m_spriteVb->Update(verts.data(), vertCount * sizeof(SpriteVertex), 0);
        m_spriteIb->Update(idxs.data(), idxCount * sizeof(std::uint32_t), 0);

        const float logicalW = (overlay2D->LogicalWidth() > 0.0f) ? overlay2D->LogicalWidth()
                                                                  : static_cast<float>(width);
        const float logicalH = (overlay2D->LogicalHeight() > 0.0f) ? overlay2D->LogicalHeight()
                                                                  : static_cast<float>(height);
        const forge::math::Mat4 ortho =
            glm::ortho(0.0f, logicalW, 0.0f, logicalH, -1.0f, 1.0f);
        const SpritePushConstants spc{ortho, isSrgbTarget ? 1.0f : 0.0f};

        cmd->BindPipeline(m_spritePipeline.get());
        cmd->PushConstants(rhi::ShaderStage::Vertex, 0, sizeof(spc), &spc);
        cmd->BindVertexBuffer(m_spriteVb.get());
        cmd->BindIndexBuffer(m_spriteIb.get());

        if (!overlay2D->Runs().empty()) {
            for (const auto& run : overlay2D->Runs()) {
                if (run.indexOffset >= idxCount) {
                    break;
                }
                const std::uint32_t drawCount = static_cast<std::uint32_t>(
                    std::min<std::size_t>(run.indexCount, idxCount - run.indexOffset));
                if (drawCount > 0) {
                    cmd->BindTexture(0, run.texture != nullptr ? run.texture : m_whiteTexture.get());
                    cmd->DrawIndexed(drawCount, 1, run.indexOffset, 0, 0);
                }
            }
        } else {
            cmd->BindTexture(0, m_whiteTexture.get());
            cmd->DrawIndexed(static_cast<std::uint32_t>(idxCount));
        }
    }

    cmd->EndRenderPass();

    m_lastDrawCalls = cmd->GetDrawCallCount();
    m_lastTriangles = cmd->GetTriangleCount();
}

std::uint32_t Renderer::PickEntityAtPixel(std::uint32_t x, std::uint32_t y) {
    if (m_idTarget == nullptr || x >= m_rtWidth || y >= m_rtHeight) {
        return 0;
    }
    auto cmd = m_device->CreateCommandList();
    cmd->Begin();
    cmd->CopyTexturePixelToBuffer(m_idTarget.get(), x, y, m_pickReadback.get());
    cmd->End();
    m_device->Submit(cmd.get(), nullptr);

    const auto* rgba = static_cast<const std::uint8_t*>(m_pickReadback->Map());
    if (rgba == nullptr) {
        return 0;
    }
    const std::uint32_t id = static_cast<std::uint32_t>(rgba[0]) |
                             (static_cast<std::uint32_t>(rgba[1]) << 8U) |
                             (static_cast<std::uint32_t>(rgba[2]) << 16U);
    m_pickReadback->Unmap();
    return id;
}

} // namespace forge::render
