#include <gtest/gtest.h>

#include <cmath>
#include <utility>

#include "MakersDozen/Tools/Surface/SkinShader.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr float NORMAL_TOLERANCE = 1.0e-4f;

RgbaImage regions() {
    RgbaImage image = makeImage(4, 1, Colour{0.0f, 0.0f, 0.0f, 0.0f});
    setPixel(image, 1, 0, Colour{1.0f, 0.0f, 0.0f, 0.0f});
    setPixel(image, 2, 0, Colour{0.0f, 0.0f, 1.0f, 0.0f});
    setPixel(image, 3, 0, Colour{0.0f, 0.0f, 0.0f, 1.0f});
    return image;
}

float redness(const std::array<float, 3>& colour) {
    return colour[0] / (colour[1] + colour[2]);
}

TEST(SkinShaderTest, MoreMelaninDarkensEveryChannel) {
    const std::array<float, 3> pale = skinAlbedo(0.0, 0.5);
    const std::array<float, 3> dark = skinAlbedo(1.0, 0.5);
    for (std::size_t channel = 0; channel < 3; ++channel) {
        EXPECT_LT(dark[channel], pale[channel]);
        EXPECT_GT(dark[channel], 0.0f);
        EXPECT_LT(pale[channel], 1.0f);
    }
    EXPECT_GT(pale[0], pale[2]);
}

TEST(SkinShaderTest, MoreHemoglobinReddens) {
    EXPECT_GT(redness(skinAlbedo(0.4, 1.0)), redness(skinAlbedo(0.4, 0.0)));
}

TEST(SkinShaderTest, ShadesLipsRedderThanSkinAndTheMouthAndEyesApart) {
    auto shader = SkinShader::create(SkinLayers{.m_pores = 0.0}, regions(), {}, 1);
    ASSERT_TRUE(shader) << shader.error().m_message;
    const SurfaceTexel skin = shader.value()->shade({0.125f, 0.5f}, 1.0f / 1024.0f);
    const SurfaceTexel lips = shader.value()->shade({0.375f, 0.5f}, 1.0f / 1024.0f);
    const SurfaceTexel mouth = shader.value()->shade({0.625f, 0.5f}, 1.0f / 1024.0f);
    const SurfaceTexel eye = shader.value()->shade({0.875f, 0.5f}, 1.0f / 1024.0f);
    EXPECT_GT(redness(lips.m_baseColour), redness(skin.m_baseColour));
    EXPECT_LT(mouth.m_baseColour[1], skin.m_baseColour[1] * 0.5f);
    EXPECT_GT(eye.m_baseColour[2], skin.m_baseColour[2]);
}

TEST(SkinShaderTest, NormalsStayUnitAndFlatWithoutDetail) {
    auto flat = SkinShader::create(SkinLayers{.m_pores = 0.0, .m_wrinkles = 0.0}, regions(), {}, 7);
    ASSERT_TRUE(flat);
    const SurfaceTexel smooth = flat.value()->shade({0.1f, 0.5f}, 1.0f / 1024.0f);
    EXPECT_NEAR(smooth.m_normal[2], 1.0f, NORMAL_TOLERANCE);
    auto detailed = SkinShader::create(SkinLayers{.m_pores = 1.0, .m_wrinkles = 1.0}, regions(), {}, 7);
    ASSERT_TRUE(detailed);
    bool tilted = false;
    for (int step = 0; step < 32; ++step) {
        const SurfaceTexel texel = detailed.value()->shade({0.01f * static_cast<float>(step), 0.37f}, 1.0f / 4096.0f);
        const float length = std::sqrt(
            texel.m_normal[0] * texel.m_normal[0] + texel.m_normal[1] * texel.m_normal[1] +
            texel.m_normal[2] * texel.m_normal[2]);
        EXPECT_NEAR(length, 1.0f, NORMAL_TOLERANCE);
        tilted = tilted || texel.m_normal[2] < 1.0f - NORMAL_TOLERANCE;
    }
    EXPECT_TRUE(tilted);
}

TEST(SkinShaderTest, DecalsCoverTheSkinWhereTheyLie) {
    SkinDecal decal{
        .m_image = makeImage(1, 1, Colour{0.0f, 0.0f, 1.0f, 1.0f}), .m_center = {0.125, 0.5}, .m_size = {0.1, 0.1}};
    std::vector<SkinDecal> decals;
    decals.push_back(std::move(decal));
    auto shader = SkinShader::create(SkinLayers{.m_pores = 0.0}, regions(), std::move(decals), 1);
    ASSERT_TRUE(shader);
    const SurfaceTexel inside = shader.value()->shade({0.125f, 0.5f}, 1.0f / 1024.0f);
    const SurfaceTexel outside = shader.value()->shade({0.125f, 0.9f}, 1.0f / 1024.0f);
    EXPECT_NEAR(inside.m_baseColour[2], 1.0f, 1.0e-3f);
    EXPECT_NEAR(inside.m_baseColour[0], 0.0f, 1.0e-3f);
    EXPECT_GT(outside.m_baseColour[0], outside.m_baseColour[2]);
}

TEST(SkinShaderTest, RefusesLayersOutsideTheUnitRangeAndAnEmptyRegionImage) {
    EXPECT_FALSE(SkinShader::create(SkinLayers{.m_melanin = 1.5}, regions(), {}, 1));
    const auto empty = SkinShader::create(SkinLayers{}, RgbaImage{}, {}, 1);
    ASSERT_FALSE(empty);
    EXPECT_EQ(empty.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
