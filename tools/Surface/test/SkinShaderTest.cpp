#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "MakersDozen/Tools/Surface/SkinShader.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr float NORMAL_TOLERANCE = 1.0e-4f;
constexpr double METRES_PER_UNIT = 2.0;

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
    auto shader = SkinShader::create(SkinLayers{.m_pores = 0.0}, regions(), {}, 1, METRES_PER_UNIT);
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
    auto flat = SkinShader::create(SkinLayers{.m_pores = 0.0, .m_wrinkles = 0.0}, regions(), {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(flat);
    const SurfaceTexel smooth = flat.value()->shade({0.1f, 0.5f}, 1.0f / 1024.0f);
    EXPECT_NEAR(smooth.m_normal[2], 1.0f, NORMAL_TOLERANCE);
    auto detailed =
        SkinShader::create(SkinLayers{.m_pores = 1.0, .m_wrinkles = 1.0}, regions(), {}, 7, METRES_PER_UNIT);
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

bool anyTilted(const SkinShader& shader, float texelSpan) {
    bool tilted = false;
    for (int step = 0; step < 64; ++step) {
        const SurfaceTexel texel = shader.shade({0.003f * static_cast<float>(step), 0.37f}, texelSpan);
        tilted = tilted || texel.m_normal[2] < 1.0f - NORMAL_TOLERANCE;
    }
    return tilted;
}

TEST(SkinShaderTest, DetailFinerThanTheTextureCanDrawIsLeftOut) {
    auto shader = SkinShader::create(SkinLayers{.m_pores = 1.0, .m_wrinkles = 1.0}, regions(), {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(shader);

    EXPECT_FALSE(anyTilted(*shader.value(), 1.0f / 512.0f));
}

TEST(SkinShaderTest, PoresShowOnlyWhereATexelIsUnderAQuarterOfAPore) {
    auto shader = SkinShader::create(SkinLayers{.m_pores = 1.0, .m_wrinkles = 0.0}, regions(), {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(shader);

    EXPECT_TRUE(anyTilted(*shader.value(), 0.0001f / static_cast<float>(METRES_PER_UNIT)));
    EXPECT_FALSE(anyTilted(*shader.value(), 0.00025f / static_cast<float>(METRES_PER_UNIT)));
}

TEST(SkinShaderTest, WrinklesShowWhereATexelIsUnderAQuarterOfAWrinkle) {
    auto shader = SkinShader::create(SkinLayers{.m_pores = 0.0, .m_wrinkles = 1.0}, regions(), {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(shader);

    EXPECT_TRUE(anyTilted(*shader.value(), 0.0005f / static_cast<float>(METRES_PER_UNIT)));
    EXPECT_FALSE(anyTilted(*shader.value(), 0.0015f / static_cast<float>(METRES_PER_UNIT)));
}

TEST(SkinShaderTest, PoresKeepTheirSizeOnTheBodyWhateverTheTextureScale) {
    auto halfScale =
        SkinShader::create(SkinLayers{.m_pores = 1.0, .m_wrinkles = 0.0}, regions(), {}, 7, METRES_PER_UNIT / 2.0);
    auto fullScale =
        SkinShader::create(SkinLayers{.m_pores = 1.0, .m_wrinkles = 0.0}, regions(), {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(halfScale);
    ASSERT_TRUE(fullScale);
    const float span = 0.00005f / static_cast<float>(METRES_PER_UNIT);
    for (int step = 0; step < 16; ++step) {
        const float u = 0.01f + 0.0002f * static_cast<float>(step);
        const SurfaceTexel near = fullScale.value()->shade({u, 0.2f}, span);
        const SurfaceTexel far = halfScale.value()->shade({2.0f * u, 0.4f}, 2.0f * span);
        for (std::size_t axis = 0; axis < 3; ++axis) {
            EXPECT_NEAR(near.m_normal[axis], far.m_normal[axis], 1.0e-4f) << step;
        }
    }
}

TEST(SkinShaderTest, RefusesATextureScaleThatIsNotPositiveAndFinite) {
    EXPECT_FALSE(SkinShader::create(SkinLayers{}, regions(), {}, 1, 0.0));
    EXPECT_FALSE(SkinShader::create(SkinLayers{}, regions(), {}, 1, -1.0));
    EXPECT_FALSE(SkinShader::create(SkinLayers{}, regions(), {}, 1, std::nan("")));
    EXPECT_FALSE(SkinShader::create(SkinLayers{}, regions(), {}, 1, std::numeric_limits<double>::infinity()));
}

TEST(SkinShaderTest, TextureScaleIsSurfaceOverTextureArea) {
    Character::CharacterMesh quad;
    quad.m_vertices = {
        Character::MeshVertex{.m_position = {0.0f, 0.0f, 0.0f}, .m_uv = {0.0f, 0.0f}},
        Character::MeshVertex{.m_position = {2.0f, 0.0f, 0.0f}, .m_uv = {1.0f, 0.0f}},
        Character::MeshVertex{.m_position = {2.0f, 0.0f, 1.0f}, .m_uv = {1.0f, 0.5f}},
        Character::MeshVertex{.m_position = {0.0f, 0.0f, 1.0f}, .m_uv = {0.0f, 0.5f}}};
    quad.m_indices = {0, 1, 2, 0, 2, 3};

    EXPECT_NEAR(metresPerTextureUnit(quad), 2.0, 1.0e-9);
    EXPECT_EQ(metresPerTextureUnit(Character::CharacterMesh{}), 0.0);
    Character::CharacterMesh flat = quad;
    for (Character::MeshVertex& vertex : flat.m_vertices) {
        vertex.m_position = {1.0f, 1.0f, 1.0f};
    }
    EXPECT_EQ(metresPerTextureUnit(flat), 0.0);
}

TEST(SkinShaderTest, DecalsCoverTheSkinWhereTheyLie) {
    SkinDecal decal{
        .m_image = makeImage(1, 1, Colour{0.0f, 0.0f, 1.0f, 1.0f}), .m_center = {0.125, 0.5}, .m_size = {0.1, 0.1}};
    std::vector<SkinDecal> decals;
    decals.push_back(std::move(decal));
    auto shader = SkinShader::create(SkinLayers{.m_pores = 0.0}, regions(), std::move(decals), 1, METRES_PER_UNIT);
    ASSERT_TRUE(shader);
    const SurfaceTexel inside = shader.value()->shade({0.125f, 0.5f}, 1.0f / 1024.0f);
    const SurfaceTexel outside = shader.value()->shade({0.125f, 0.9f}, 1.0f / 1024.0f);
    EXPECT_NEAR(inside.m_baseColour[2], 1.0f, 1.0e-3f);
    EXPECT_NEAR(inside.m_baseColour[0], 0.0f, 1.0e-3f);
    EXPECT_GT(outside.m_baseColour[0], outside.m_baseColour[2]);
}

TEST(SkinShaderTest, ShadesTheSkinWithItsRoughnessAndNoOcclusion) {
    auto shader =
        SkinShader::create(SkinLayers{.m_pores = 0.0, .m_roughness = 0.35}, regions(), {}, 1, METRES_PER_UNIT);
    ASSERT_TRUE(shader) << shader.error().m_message;
    const SurfaceTexel texel = shader.value()->shade({0.125f, 0.5f}, 1.0f / 1024.0f);
    EXPECT_FLOAT_EQ(texel.m_roughness, 0.35f);
    EXPECT_FLOAT_EQ(texel.m_occlusion, 1.0f);
}

std::vector<std::array<float, 3>> coloursAlongTheBody(const SkinShader& shader, float texelSpan) {
    std::vector<std::array<float, 3>> colours;
    for (int step = 0; step < 64; ++step) {
        colours.push_back(shader.shade({0.125f, 0.003f * static_cast<float>(step)}, texelSpan).m_baseColour);
    }
    return colours;
}

bool allEqual(const std::vector<std::array<float, 3>>& colours) {
    return std::all_of(
        colours.begin(), colours.end(), [&](const std::array<float, 3>& colour) { return colour == colours.front(); });
}

TEST(SkinShaderTest, MottlingMakesTheToneUneven) {
    auto even = SkinShader::create(SkinLayers{.m_pores = 0.0, .m_mottling = 0.0}, regions(), {}, 7, METRES_PER_UNIT);
    auto mottled = SkinShader::create(SkinLayers{.m_pores = 0.0, .m_mottling = 1.0}, regions(), {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(even);
    ASSERT_TRUE(mottled);
    EXPECT_TRUE(allEqual(coloursAlongTheBody(*even.value(), 1.0f / 4096.0f)));
    const std::vector<std::array<float, 3>> colours = coloursAlongTheBody(*mottled.value(), 1.0f / 4096.0f);
    EXPECT_FALSE(allEqual(colours));
    const std::array<float, 3> base = skinAlbedo(SkinLayers{}.m_melanin, SkinLayers{}.m_hemoglobin);
    for (const std::array<float, 3>& colour : colours) {
        EXPECT_NEAR(colour[1], base[1], base[1] * 0.35f);
    }
}

float relativeGreenSpread(const std::vector<std::array<float, 3>>& colours) {
    const auto [least, most] = std::minmax_element(
        colours.begin(), colours.end(), [](const std::array<float, 3>& a, const std::array<float, 3>& b) {
            return a[1] < b[1];
        });
    return ((*most)[1] - (*least)[1]) / (*most)[1];
}

TEST(SkinShaderTest, MottlingVariesTheBloodEvenInSkinWithoutMelanin) {
    auto shader = SkinShader::create(
        SkinLayers{.m_melanin = 0.0, .m_pores = 0.0, .m_mottling = 1.0}, regions(), {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(shader);
    EXPECT_FALSE(allEqual(coloursAlongTheBody(*shader.value(), 1.0f / 4096.0f)));
}

TEST(SkinShaderTest, MottlingVariesDarkSkinMoreThanPaleSkinAsItVariesTheMelanin) {
    auto pale = SkinShader::create(
        SkinLayers{.m_melanin = 0.0, .m_pores = 0.0, .m_mottling = 1.0}, regions(), {}, 7, METRES_PER_UNIT);
    auto dark = SkinShader::create(
        SkinLayers{.m_melanin = 0.9, .m_pores = 0.0, .m_mottling = 1.0}, regions(), {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(pale);
    ASSERT_TRUE(dark);
    EXPECT_GT(
        relativeGreenSpread(coloursAlongTheBody(*dark.value(), 1.0f / 4096.0f)),
        2.0f * relativeGreenSpread(coloursAlongTheBody(*pale.value(), 1.0f / 4096.0f)));
}

TEST(SkinShaderTest, MottlingFinerThanTheTextureCanDrawIsLeftOut) {
    auto mottled = SkinShader::create(SkinLayers{.m_pores = 0.0, .m_mottling = 1.0}, regions(), {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(mottled);
    EXPECT_TRUE(allEqual(coloursAlongTheBody(*mottled.value(), 0.02f / static_cast<float>(METRES_PER_UNIT))));
}

TEST(SkinShaderTest, PoresTheTextureCannotDrawRoughenTheSkinInstead) {
    auto shader = SkinShader::create(
        SkinLayers{.m_pores = 1.0, .m_wrinkles = 0.0, .m_roughness = 0.5}, regions(), {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(shader);
    const float drawn =
        shader.value()->shade({0.125f, 0.5f}, 0.0001f / static_cast<float>(METRES_PER_UNIT)).m_roughness;
    const float undrawn =
        shader.value()->shade({0.125f, 0.5f}, 0.001f / static_cast<float>(METRES_PER_UNIT)).m_roughness;
    EXPECT_FLOAT_EQ(drawn, 0.5f);
    EXPECT_NEAR(undrawn, std::sqrt(0.5f * 0.5f + 0.6f * 0.6f), 1.0e-5f);
}

TEST(SkinShaderTest, LipsNailsTheMouthAndTheEyesAreSmootherThanSkin) {
    auto shader = SkinShader::create(SkinLayers{.m_pores = 0.0, .m_roughness = 0.6}, regions(), {}, 1, METRES_PER_UNIT);
    RgbaImage nailImage = makeImage(1, 1, Colour{0.0f, 1.0f, 0.0f, 0.0f});
    auto nails = SkinShader::create(SkinLayers{.m_pores = 0.0, .m_roughness = 0.6}, nailImage, {}, 1, METRES_PER_UNIT);
    ASSERT_TRUE(shader);
    ASSERT_TRUE(nails);
    const float skin = shader.value()->shade({0.125f, 0.5f}, 1.0f / 1024.0f).m_roughness;
    const float lips = shader.value()->shade({0.375f, 0.5f}, 1.0f / 1024.0f).m_roughness;
    const float mouth = shader.value()->shade({0.625f, 0.5f}, 1.0f / 1024.0f).m_roughness;
    const float eye = shader.value()->shade({0.875f, 0.5f}, 1.0f / 1024.0f).m_roughness;
    const float nail = nails.value()->shade({0.5f, 0.5f}, 1.0f / 1024.0f).m_roughness;
    EXPECT_FLOAT_EQ(skin, 0.6f);
    EXPECT_LT(lips, skin);
    EXPECT_LT(nail, lips);
    EXPECT_LT(mouth, nail);
    EXPECT_LT(eye, mouth);
}

TEST(SkinShaderTest, RefusesLayersOutsideTheUnitRangeAndAnEmptyRegionImage) {
    EXPECT_FALSE(SkinShader::create(SkinLayers{.m_melanin = 1.5}, regions(), {}, 1, METRES_PER_UNIT));
    EXPECT_FALSE(SkinShader::create(SkinLayers{.m_roughness = 1.5}, regions(), {}, 1, METRES_PER_UNIT));
    EXPECT_FALSE(SkinShader::create(SkinLayers{.m_mottling = -0.1}, regions(), {}, 1, METRES_PER_UNIT));
    const auto empty = SkinShader::create(SkinLayers{}, RgbaImage{}, {}, 1, METRES_PER_UNIT);
    ASSERT_FALSE(empty);
    EXPECT_EQ(empty.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
