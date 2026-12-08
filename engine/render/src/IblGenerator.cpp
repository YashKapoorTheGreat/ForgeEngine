#include "IblGenerator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace forge::render {

namespace {

std::uint16_t FloatToHalf(float value) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    const std::uint32_t sign = (bits >> 16U) & 0x8000U;
    std::int32_t exp = static_cast<std::int32_t>((bits >> 23U) & 0xFFU) - 127 + 15;
    std::uint32_t mant = (bits & 0x7FFFFFU) >> 13U;
    if (exp <= 0) {
        return static_cast<std::uint16_t>(sign);
    }
    if (exp >= 31) {
        return static_cast<std::uint16_t>(sign | 0x7C00U);
    }
    return static_cast<std::uint16_t>(sign | (static_cast<std::uint32_t>(exp) << 10U) | mant);
}

forge::math::Vec3 FaceUvToDir(std::uint32_t face, float u, float v) {
    // Standard Vulkan/OpenGL cubemap face orientations
    const float s = u * 2.0f - 1.0f;
    const float t = v * 2.0f - 1.0f;
    switch (face) {
    case 0: return glm::normalize(forge::math::Vec3(1.0f, -t, -s));  // +X
    case 1: return glm::normalize(forge::math::Vec3(-1.0f, -t, s));  // -X
    case 2: return glm::normalize(forge::math::Vec3(s, 1.0f, t));    // +Y
    case 3: return glm::normalize(forge::math::Vec3(s, -1.0f, -t));  // -Y
    case 4: return glm::normalize(forge::math::Vec3(s, -t, 1.0f));   // +Z
    default: return glm::normalize(forge::math::Vec3(-s, -t, -1.0f)); // -Z
    }
}

forge::math::Vec3 SampleProceduralHdrSky(const forge::math::Vec3& dir,
                                         const forge::math::Vec3& sunDir) {
    const float up = std::clamp(dir.y, -1.0f, 1.0f);
    const forge::math::Vec3 zenith{0.08f, 0.27f, 0.72f};
    const forge::math::Vec3 horizon{0.50f, 0.62f, 0.78f};
    const forge::math::Vec3 ground{0.24f, 0.27f, 0.32f};

    forge::math::Vec3 sky;
    if (up >= 0.0f) {
        const float t = std::pow(1.0f - up, 3.0f);
        sky = glm::mix(zenith, horizon, t);
    } else {
        const float t = std::pow(std::clamp(-up * 2.5f, 0.0f, 1.0f), 0.7f);
        sky = glm::mix(horizon * 0.65f, ground, t);
    }

    const float sunAmt = std::max(glm::dot(dir, glm::normalize(-sunDir)), 0.0f);
    sky += forge::math::Vec3(1.0f, 0.85f, 0.60f) * std::pow(sunAmt, 16.0f) * 0.65f;
    sky += forge::math::Vec3(1.0f, 0.94f, 0.82f) * std::pow(sunAmt, 256.0f) * 5.0f;
    return sky;
}

float RadicalInverseVdC(std::uint32_t bits) {
    bits = (bits << 16U) | (bits >> 16U);
    bits = ((bits & 0x55555555U) << 1U) | ((bits & 0xAAAAAAAAU) >> 1U);
    bits = ((bits & 0x33333333U) << 2U) | ((bits & 0xCCCCCCCCU) >> 2U);
    bits = ((bits & 0x0F0F0F0FU) << 4U) | ((bits & 0xF0F0F0F0U) >> 4U);
    bits = ((bits & 0x00FF00FFU) << 8U) | ((bits & 0xFF00FF00U) >> 8U);
    return static_cast<float>(bits) * 2.3283064365386963e-10f;
}

forge::math::Vec2 Hammersley(std::uint32_t i, std::uint32_t n) {
    return {static_cast<float>(i) / static_cast<float>(n), RadicalInverseVdC(i)};
}

forge::math::Vec3 ImportanceSampleGGX(const forge::math::Vec2& xi,
                                      const forge::math::Vec3& N,
                                      float roughness) {
    const float a = roughness * roughness;
    const float phi = 2.0f * forge::math::kPi * xi.x;
    const float cosTheta = std::sqrt((1.0f - xi.y) / (1.0f + (a * a - 1.0f) * xi.y));
    const float sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));

    const forge::math::Vec3 H{std::cos(phi) * sinTheta, std::sin(phi) * sinTheta, cosTheta};
    const forge::math::Vec3 up =
        std::abs(N.z) < 0.999f ? forge::math::Vec3(0, 0, 1) : forge::math::Vec3(1, 0, 0);
    const forge::math::Vec3 tangent = glm::normalize(glm::cross(up, N));
    const forge::math::Vec3 bitangent = glm::cross(N, tangent);
    return glm::normalize(tangent * H.x + bitangent * H.y + N * H.z);
}

float GeometrySchlickGGX(float NdotV, float roughness) {
    const float a = roughness;
    const float k = (a * a) / 2.0f;
    return NdotV / std::max(NdotV * (1.0f - k) + k, 0.0001f);
}

float GeometrySmith(const forge::math::Vec3& N,
                    const forge::math::Vec3& V,
                    const forge::math::Vec3& L,
                    float roughness) {
    return GeometrySchlickGGX(std::max(glm::dot(N, V), 0.0f), roughness) *
           GeometrySchlickGGX(std::max(glm::dot(N, L), 0.0f), roughness);
}

forge::math::Vec2 IntegrateBRDF(float NdotV, float roughness) {
    const forge::math::Vec3 V{std::sqrt(std::max(0.0f, 1.0f - NdotV * NdotV)), 0.0f, NdotV};
    float A = 0.0f;
    float B = 0.0f;
    const forge::math::Vec3 N{0.0f, 0.0f, 1.0f};
    constexpr std::uint32_t kSamples = 64U;

    for (std::uint32_t i = 0; i < kSamples; ++i) {
        const forge::math::Vec2 xi = Hammersley(i, kSamples);
        const forge::math::Vec3 H = ImportanceSampleGGX(xi, N, roughness);
        const forge::math::Vec3 L = glm::normalize(2.0f * glm::dot(V, H) * H - V);

        const float NdotL = std::max(L.z, 0.0f);
        const float NdotH = std::max(H.z, 0.0f);
        const float VdotH = std::max(glm::dot(V, H), 0.0f);

        if (NdotL > 0.0f) {
            const float G = GeometrySmith(N, V, L, roughness);
            const float G_Vis = (G * VdotH) / std::max(NdotH * NdotV, 0.0001f);
            const float Fc = std::pow(1.0f - VdotH, 5.0f);
            A += (1.0f - Fc) * G_Vis;
            B += Fc * G_Vis;
        }
    }
    return {A / static_cast<float>(kSamples), B / static_cast<float>(kSamples)};
}

} // namespace

IblTextures GenerateProceduralIbl(rhi::IGpuDevice* device, const forge::math::Vec3& sunDir) {
    IblTextures out;
    const forge::math::Vec3 normSun = glm::normalize(sunDir);

    // 1. HDR Sky Environment Cubemap (64x64x6 RGBA16F)
    constexpr std::uint32_t kEnvSize = 64;
    std::array<std::vector<std::uint16_t>, 6> envFaces;
    std::array<rhi::TextureSubresourceData, 6> envSubs{};
    for (std::uint32_t f = 0; f < 6; ++f) {
        envFaces[f].resize(kEnvSize * kEnvSize * 4U);
        for (std::uint32_t y = 0; y < kEnvSize; ++y) {
            for (std::uint32_t x = 0; x < kEnvSize; ++x) {
                const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(kEnvSize);
                const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(kEnvSize);
                const auto c = SampleProceduralHdrSky(FaceUvToDir(f, u, v), normSun);
                const std::size_t idx = (y * kEnvSize + x) * 4U;
                envFaces[f][idx + 0] = FloatToHalf(c.r);
                envFaces[f][idx + 1] = FloatToHalf(c.g);
                envFaces[f][idx + 2] = FloatToHalf(c.b);
                envFaces[f][idx + 3] = FloatToHalf(1.0f);
            }
        }
        envSubs[f] = {envFaces[f].data(), 0, f, envFaces[f].size() * sizeof(std::uint16_t)};
    }
    rhi::TextureDesc envDesc{kEnvSize, kEnvSize, 1, rhi::TextureFormat::RGBA16_FLOAT,
                             rhi::TextureUsage::Sampled, true, true};
    out.envCubemap = device->CreateTextureSubresources(envDesc, envSubs);

    // 2. Irradiance Cubemap (16x16x6 RGBA16F)
    constexpr std::uint32_t kIrrSize = 16;
    std::array<std::vector<std::uint16_t>, 6> irrFaces;
    std::array<rhi::TextureSubresourceData, 6> irrSubs{};
    for (std::uint32_t f = 0; f < 6; ++f) {
        irrFaces[f].resize(kIrrSize * kIrrSize * 4U);
        for (std::uint32_t y = 0; y < kIrrSize; ++y) {
            for (std::uint32_t x = 0; x < kIrrSize; ++x) {
                const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(kIrrSize);
                const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(kIrrSize);
                const auto N = FaceUvToDir(f, u, v);
                const auto up =
                    std::abs(N.y) < 0.999f ? forge::math::Vec3(0, 1, 0) : forge::math::Vec3(1, 0, 0);
                const auto right = glm::normalize(glm::cross(up, N));
                const auto tangentUp = glm::cross(N, right);

                forge::math::Vec3 irr{0.0f};
                int samples = 0;
                for (int i = 0; i < 8; ++i) {
                    const float phi = (static_cast<float>(i) / 8.0f) * 2.0f * forge::math::kPi;
                    for (int j = 0; j < 4; ++j) {
                        const float theta =
                            ((static_cast<float>(j) + 0.5f) / 4.0f) * (0.5f * forge::math::kPi);
                        const forge::math::Vec3 tanSample{std::sin(theta) * std::cos(phi),
                                                          std::sin(theta) * std::sin(phi),
                                                          std::cos(theta)};
                        const forge::math::Vec3 dir =
                            tanSample.x * right + tanSample.y * tangentUp + tanSample.z * N;
                        irr += SampleProceduralHdrSky(dir, normSun) * std::cos(theta) * std::sin(theta);
                        ++samples;
                    }
                }
                irr = forge::math::kPi * irr / static_cast<float>(samples);
                const std::size_t idx = (y * kIrrSize + x) * 4U;
                irrFaces[f][idx + 0] = FloatToHalf(irr.r);
                irrFaces[f][idx + 1] = FloatToHalf(irr.g);
                irrFaces[f][idx + 2] = FloatToHalf(irr.b);
                irrFaces[f][idx + 3] = FloatToHalf(1.0f);
            }
        }
        irrSubs[f] = {irrFaces[f].data(), 0, f, irrFaces[f].size() * sizeof(std::uint16_t)};
    }
    rhi::TextureDesc irrDesc{kIrrSize, kIrrSize, 1, rhi::TextureFormat::RGBA16_FLOAT,
                             rhi::TextureUsage::Sampled, true, true};
    out.irradianceCubemap = device->CreateTextureSubresources(irrDesc, irrSubs);

    // 3. Prefiltered Specular Cubemap (32x32x6, 5 mips RGBA16F)
    constexpr std::uint32_t kPrefSize = 32;
    constexpr std::uint32_t kPrefMips = 5;
    std::vector<std::vector<std::uint16_t>> prefStorage(kPrefMips * 6U);
    std::vector<rhi::TextureSubresourceData> prefSubs;
    prefSubs.reserve(kPrefMips * 6U);

    for (std::uint32_t mip = 0; mip < kPrefMips; ++mip) {
        const std::uint32_t sz = std::max(1U, kPrefSize >> mip);
        const float roughness = static_cast<float>(mip) / static_cast<float>(kPrefMips - 1);
        for (std::uint32_t f = 0; f < 6; ++f) {
            auto& buf = prefStorage[mip * 6U + f];
            buf.resize(sz * sz * 4U);
            for (std::uint32_t y = 0; y < sz; ++y) {
                for (std::uint32_t x = 0; x < sz; ++x) {
                    const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(sz);
                    const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(sz);
                    const auto N = FaceUvToDir(f, u, v);
                    const auto R = N;
                    const auto V = R;

                    forge::math::Vec3 prefiltered{0.0f};
                    float totalWeight = 0.0f;
                    constexpr std::uint32_t kSamples = 32U;
                    for (std::uint32_t i = 0; i < kSamples; ++i) {
                        const auto xi = Hammersley(i, kSamples);
                        const auto H = ImportanceSampleGGX(xi, N, std::max(roughness, 0.04f));
                        const auto L = glm::normalize(2.0f * glm::dot(V, H) * H - V);
                        const float NdotL = std::max(glm::dot(N, L), 0.0f);
                        if (NdotL > 0.0f) {
                            prefiltered += SampleProceduralHdrSky(L, normSun) * NdotL;
                            totalWeight += NdotL;
                        }
                    }
                    prefiltered /= std::max(totalWeight, 0.001f);
                    const std::size_t idx = (y * sz + x) * 4U;
                    buf[idx + 0] = FloatToHalf(prefiltered.r);
                    buf[idx + 1] = FloatToHalf(prefiltered.g);
                    buf[idx + 2] = FloatToHalf(prefiltered.b);
                    buf[idx + 3] = FloatToHalf(1.0f);
                }
            }
            prefSubs.push_back({buf.data(), mip, f, buf.size() * sizeof(std::uint16_t)});
        }
    }
    rhi::TextureDesc prefDesc{kPrefSize, kPrefSize, kPrefMips, rhi::TextureFormat::RGBA16_FLOAT,
                              rhi::TextureUsage::Sampled, true, true};
    out.prefilteredCubemap = device->CreateTextureSubresources(prefDesc, prefSubs);

    // 4. BRDF Integration LUT (64x64 RG16F)
    constexpr std::uint32_t kLutSize = 64;
    std::vector<std::uint16_t> lutPixels(kLutSize * kLutSize * 2U);
    for (std::uint32_t y = 0; y < kLutSize; ++y) {
        const float roughness = (static_cast<float>(y) + 0.5f) / static_cast<float>(kLutSize);
        for (std::uint32_t x = 0; x < kLutSize; ++x) {
            const float ndotv = (static_cast<float>(x) + 0.5f) / static_cast<float>(kLutSize);
            const auto brdf = IntegrateBRDF(std::max(ndotv, 0.01f), std::max(roughness, 0.01f));
            const std::size_t idx = (y * kLutSize + x) * 2U;
            lutPixels[idx + 0] = FloatToHalf(brdf.x);
            lutPixels[idx + 1] = FloatToHalf(brdf.y);
        }
    }
    rhi::TextureDesc lutDesc{kLutSize, kLutSize, 1, rhi::TextureFormat::RG16_FLOAT,
                             rhi::TextureUsage::Sampled, false, true};
    out.brdfLut = device->CreateTexture(lutDesc, lutPixels.data());

    return out;
}

} // namespace forge::render
