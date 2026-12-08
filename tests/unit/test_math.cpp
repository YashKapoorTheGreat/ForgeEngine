#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "forge/assets/AssetImporters.hpp"
#include "forge/core/Math.hpp"

using Catch::Matchers::WithinAbs;

TEST_CASE("Math Transform produces expected translation matrix", "[core][math]") {
    forge::math::Transform t;
    t.position = forge::math::Vec3(3.0f, 4.0f, 5.0f);
    t.scale = forge::math::Vec3(2.0f, 2.0f, 2.0f);

    const forge::math::Mat4 m = t.ToMatrix();
    const forge::math::Vec4 pt = m * forge::math::Vec4(1.0f, 1.0f, 1.0f, 1.0f);

    REQUIRE_THAT(pt.x, WithinAbs(5.0f, 1e-5f));
    REQUIRE_THAT(pt.y, WithinAbs(6.0f, 1e-5f));
    REQUIRE_THAT(pt.z, WithinAbs(7.0f, 1e-5f));
}

TEST_CASE("AABB Contains and Intersects", "[core][math]") {
    const forge::math::AABB a{forge::math::Vec3(-1.0f), forge::math::Vec3(1.0f)};
    const forge::math::AABB b{forge::math::Vec3(0.5f), forge::math::Vec3(2.0f)};
    const forge::math::AABB c{forge::math::Vec3(3.0f), forge::math::Vec3(4.0f)};

    REQUIRE(a.Contains(forge::math::Vec3(0.0f)));
    REQUIRE_FALSE(a.Contains(forge::math::Vec3(2.0f)));
    REQUIRE(a.Intersects(b));
    REQUIRE_FALSE(a.Intersects(c));
}

TEST_CASE("PerspectiveReversedZ maps near to 1.0 and far to 0.0", "[core][math][render]") {
    const float nearZ = 0.08f;
    const float farZ = 250.0f;
    const forge::math::Mat4 proj =
        forge::math::PerspectiveReversedZ(forge::math::Radians(70.0f), 16.0f / 9.0f, nearZ, farZ);

    auto projectZ = [&](float viewZ) -> float {
        const forge::math::Vec4 clip = proj * forge::math::Vec4(0.0f, 0.0f, viewZ, 1.0f);
        return clip.z / clip.w;
    };

    REQUIRE_THAT(projectZ(-nearZ), WithinAbs(1.0f, 1e-4f));
    REQUIRE_THAT(projectZ(-farZ), WithinAbs(0.0f, 1e-4f));
    // Reversed-Z preserves far precision smoothly instead of collapsing to 0.9999+
    const float midZ = projectZ(-50.0f);
    REQUIRE(midZ > 0.0005f);
    REQUIRE(midZ < 0.02f);
}

TEST_CASE("Padded tile atlas UVs and sRGB mip chain prevent border bleed", "[assets][textures]") {
    const auto uv0 = forge::assets::ComputePaddedTileUv(0, 0, 8, 4, 64, 2);
    // Tile cell width = 64 + 4 = 68px; total width = 544px
    REQUIRE_THAT(uv0.u0, WithinAbs(2.5f / 544.0f, 1e-5f));
    REQUIRE_THAT(uv0.u1, WithinAbs(65.5f / 544.0f, 1e-5f));
    REQUIRE(uv0.u0 > 0.0f);
    REQUIRE(uv0.u1 < 1.0f / 8.0f);

    forge::assets::TextureData redTile{16, 16, std::vector<std::uint8_t>(16 * 16 * 4U)};
    forge::assets::TextureData blueTile{16, 16, std::vector<std::uint8_t>(16 * 16 * 4U)};
    for (std::size_t i = 0; i < 16 * 16; ++i) {
        redTile.rgbaPixels[i * 4 + 0] = 240;
        redTile.rgbaPixels[i * 4 + 1] = 20;
        redTile.rgbaPixels[i * 4 + 2] = 20;
        redTile.rgbaPixels[i * 4 + 3] = 255;
        blueTile.rgbaPixels[i * 4 + 0] = 20;
        blueTile.rgbaPixels[i * 4 + 1] = 40;
        blueTile.rgbaPixels[i * 4 + 2] = 245;
        blueTile.rgbaPixels[i * 4 + 3] = 255;
    }

    const std::vector<forge::assets::TextureData> tiles{redTile, blueTile};
    const auto packed = forge::assets::PackPaddedTileAtlas(tiles, 2, 1, 2);
    REQUIRE(packed.width == 40U);
    REQUIRE(packed.height == 20U);
    // Gutter pixel at x=19 (right border of tile 0 padding) must stay red, zero blue bleed!
    const std::size_t gutterIdx = (10ULL * packed.width + 19ULL) * 4ULL;
    REQUIRE(packed.rgbaPixels[gutterIdx + 0] == 240);
    REQUIRE(packed.rgbaPixels[gutterIdx + 2] == 20);

    const auto mips = forge::assets::GenerateMipChain(redTile, true, false);
    REQUIRE(mips.size() == 5U); // 16, 8, 4, 2, 1
    REQUIRE(mips.back().width == 1U);
    REQUIRE(mips.back().rgbaPixels[0] >= 238);
}
