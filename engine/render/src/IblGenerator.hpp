#pragma once

#include "forge/core/Math.hpp"
#include "forge/rhi/RhiDevice.hpp"

#include <memory>

namespace forge::render {

struct IblTextures {
    std::unique_ptr<rhi::ITexture> envCubemap;
    std::unique_ptr<rhi::ITexture> irradianceCubemap;
    std::unique_ptr<rhi::ITexture> prefilteredCubemap;
    std::unique_ptr<rhi::ITexture> brdfLut;
};

/// @brief Generates physically-based split-sum IBL cubemaps and BRDF LUT from a procedural HDR sky.
IblTextures GenerateProceduralIbl(rhi::IGpuDevice* device, const forge::math::Vec3& sunDir);

} // namespace forge::render
