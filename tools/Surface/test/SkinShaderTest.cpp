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
    auto shader = SkinShader::create(SkinLayers{.m_pores = 0.0}, regions(), {}, {}, 1, METRES_PER_UNIT);
    ASSERT_TRUE(shader) << shader.error().m_message;
    const SurfaceTexel skin = shader.value()->shade({0.125f, 0.5f}, 1.0f / 1024.0f);
    const SurfaceTexel lips = shader.value()->shade({0.375f, 0.5f}, 1.0f / 1024.0f);
    const SurfaceTexel mouth = shader.value()->shade({0.625f, 0.5f}, 1.0f / 1024.0f);
    const SurfaceTexel eye = shader.value()->shade({0.875f, 0.5f}, 1.0f / 1024.0f);
    EXPECT_GT(redness(lips.m_baseColour), redness(skin.m_baseColour));
    EXPECT_LT(mouth.m_baseColour[1], skin.m_baseColour[1] * 0.5f);
    EXPECT_GT(eye.m_baseColour[2], skin.m_baseColour[2]);
}

TEST(SkinShaderTest, ShadesBothSidesOfTheEyeWhiteAndTheSocketApart) {
    RgbaImage eyes = makeImage(4, 1, Colour{0.0f, 0.0f, 0.0f, 1.0f});
    setPixel(eyes, 1, 0, Colour{0.0f, 0.0f, 0.0f, 170.0f / 255.0f});
    setPixel(eyes, 2, 0, Colour{0.0f, 0.0f, 0.0f, 127.0f / 255.0f});
    setPixel(eyes, 3, 0, Colour{0.0f, 0.0f, 0.0f, 126.0f / 255.0f});
    auto shader = SkinShader::create(SkinLayers{.m_pores = 0.0}, eyes, {}, {}, 1, METRES_PER_UNIT);
    ASSERT_TRUE(shader) << shader.error().m_message;
    const SurfaceTexel back = shader.value()->shade({0.125f, 0.5f}, 1.0f / 1024.0f);
    const SurfaceTexel front = shader.value()->shade({0.375f, 0.5f}, 1.0f / 1024.0f);
    const SurfaceTexel edge = shader.value()->shade({0.625f, 0.5f}, 1.0f / 1024.0f);
    const SurfaceTexel socket = shader.value()->shade({0.875f, 0.5f}, 1.0f / 1024.0f);
    EXPECT_EQ(front.m_baseColour, back.m_baseColour);
    EXPECT_EQ(edge.m_baseColour, back.m_baseColour);
    EXPECT_FLOAT_EQ(front.m_roughness, back.m_roughness);
    EXPECT_GT(back.m_baseColour[1], 0.7f);
    EXPECT_LT(socket.m_baseColour[1], 0.2f);
}

TEST(SkinShaderTest, NormalsStayUnitAndFlatWithoutDetail) {
    auto flat =
        SkinShader::create(SkinLayers{.m_pores = 0.0, .m_wrinkles = 0.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(flat);
    const SurfaceTexel smooth = flat.value()->shade({0.1f, 0.5f}, 1.0f / 1024.0f);
    EXPECT_NEAR(smooth.m_normal[2], 1.0f, NORMAL_TOLERANCE);
    auto detailed =
        SkinShader::create(SkinLayers{.m_pores = 1.0, .m_wrinkles = 1.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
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
    auto shader =
        SkinShader::create(SkinLayers{.m_pores = 1.0, .m_wrinkles = 1.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(shader);

    EXPECT_FALSE(anyTilted(*shader.value(), 1.0f / 512.0f));
}

TEST(SkinShaderTest, PoresShowOnlyWhereATexelIsUnderAQuarterOfAPore) {
    auto shader =
        SkinShader::create(SkinLayers{.m_pores = 1.0, .m_wrinkles = 0.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(shader);

    EXPECT_TRUE(anyTilted(*shader.value(), 0.0001f / static_cast<float>(METRES_PER_UNIT)));
    EXPECT_FALSE(anyTilted(*shader.value(), 0.00025f / static_cast<float>(METRES_PER_UNIT)));
}

TEST(SkinShaderTest, WrinklesShowWhereATexelIsUnderAQuarterOfAWrinkle) {
    auto shader =
        SkinShader::create(SkinLayers{.m_pores = 0.0, .m_wrinkles = 1.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(shader);

    EXPECT_TRUE(anyTilted(*shader.value(), 0.0005f / static_cast<float>(METRES_PER_UNIT)));
    EXPECT_FALSE(anyTilted(*shader.value(), 0.0015f / static_cast<float>(METRES_PER_UNIT)));
}

TEST(SkinShaderTest, PoresKeepTheirSizeOnTheBodyWhateverTheTextureScale) {
    auto halfScale =
        SkinShader::create(SkinLayers{.m_pores = 1.0, .m_wrinkles = 0.0}, regions(), {}, {}, 7, METRES_PER_UNIT / 2.0);
    auto fullScale =
        SkinShader::create(SkinLayers{.m_pores = 1.0, .m_wrinkles = 0.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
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
    EXPECT_FALSE(SkinShader::create(SkinLayers{}, regions(), {}, {}, 1, 0.0));
    EXPECT_FALSE(SkinShader::create(SkinLayers{}, regions(), {}, {}, 1, -1.0));
    EXPECT_FALSE(SkinShader::create(SkinLayers{}, regions(), {}, {}, 1, std::nan("")));
    EXPECT_FALSE(SkinShader::create(SkinLayers{}, regions(), {}, {}, 1, std::numeric_limits<double>::infinity()));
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
    auto shader = SkinShader::create(SkinLayers{.m_pores = 0.0}, regions(), std::move(decals), {}, 1, METRES_PER_UNIT);
    ASSERT_TRUE(shader);
    const SurfaceTexel inside = shader.value()->shade({0.125f, 0.5f}, 1.0f / 1024.0f);
    const SurfaceTexel outside = shader.value()->shade({0.125f, 0.9f}, 1.0f / 1024.0f);
    EXPECT_NEAR(inside.m_baseColour[2], 1.0f, 1.0e-3f);
    EXPECT_NEAR(inside.m_baseColour[0], 0.0f, 1.0e-3f);
    EXPECT_GT(outside.m_baseColour[0], outside.m_baseColour[2]);
}

TEST(SkinShaderTest, ShadesTheSkinWithItsRoughnessAndNoOcclusion) {
    auto shader =
        SkinShader::create(SkinLayers{.m_pores = 0.0, .m_roughness = 0.35}, regions(), {}, {}, 1, METRES_PER_UNIT);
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
    auto even =
        SkinShader::create(SkinLayers{.m_pores = 0.0, .m_mottling = 0.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
    auto mottled =
        SkinShader::create(SkinLayers{.m_pores = 0.0, .m_mottling = 1.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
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
        SkinLayers{.m_melanin = 0.0, .m_pores = 0.0, .m_mottling = 1.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(shader);
    EXPECT_FALSE(allEqual(coloursAlongTheBody(*shader.value(), 1.0f / 4096.0f)));
}

TEST(SkinShaderTest, MottlingVariesDarkSkinMoreThanPaleSkinAsItVariesTheMelanin) {
    auto pale = SkinShader::create(
        SkinLayers{.m_melanin = 0.0, .m_pores = 0.0, .m_mottling = 1.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
    auto dark = SkinShader::create(
        SkinLayers{.m_melanin = 0.9, .m_pores = 0.0, .m_mottling = 1.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(pale);
    ASSERT_TRUE(dark);
    EXPECT_GT(
        relativeGreenSpread(coloursAlongTheBody(*dark.value(), 1.0f / 4096.0f)),
        2.0f * relativeGreenSpread(coloursAlongTheBody(*pale.value(), 1.0f / 4096.0f)));
}

TEST(SkinShaderTest, MottlingFinerThanTheTextureCanDrawIsLeftOut) {
    auto mottled =
        SkinShader::create(SkinLayers{.m_pores = 0.0, .m_mottling = 1.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(mottled);
    EXPECT_TRUE(allEqual(coloursAlongTheBody(*mottled.value(), 0.02f / static_cast<float>(METRES_PER_UNIT))));
}

TEST(SkinShaderTest, PoresRoughenTheSkinAlikeHoweverFinelyItIsTextured) {
    auto shader = SkinShader::create(
        SkinLayers{.m_pores = 1.0, .m_wrinkles = 0.0, .m_roughness = 0.5}, regions(), {}, {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(shader);
    const float drawn =
        shader.value()->shade({0.125f, 0.5f}, 0.0001f / static_cast<float>(METRES_PER_UNIT)).m_roughness;
    const float undrawn =
        shader.value()->shade({0.125f, 0.5f}, 0.001f / static_cast<float>(METRES_PER_UNIT)).m_roughness;
    EXPECT_NEAR(drawn, std::sqrt(0.5f * 0.5f + 0.6f * 0.6f), 1.0e-5f);
    EXPECT_FLOAT_EQ(undrawn, drawn);
}

TEST(SkinShaderTest, LipsNailsTheMouthAndTheEyesAreSmootherThanSkin) {
    auto shader =
        SkinShader::create(SkinLayers{.m_pores = 0.0, .m_roughness = 0.6}, regions(), {}, {}, 1, METRES_PER_UNIT);
    RgbaImage nailImage = makeImage(1, 1, Colour{0.0f, 1.0f, 0.0f, 0.0f});
    auto nails =
        SkinShader::create(SkinLayers{.m_pores = 0.0, .m_roughness = 0.6}, nailImage, {}, {}, 1, METRES_PER_UNIT);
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
    EXPECT_FALSE(SkinShader::create(SkinLayers{.m_melanin = 1.5}, regions(), {}, {}, 1, METRES_PER_UNIT));
    EXPECT_FALSE(SkinShader::create(SkinLayers{.m_roughness = 1.5}, regions(), {}, {}, 1, METRES_PER_UNIT));
    EXPECT_FALSE(SkinShader::create(SkinLayers{.m_mottling = -0.1}, regions(), {}, {}, 1, METRES_PER_UNIT));
    const auto empty = SkinShader::create(SkinLayers{}, RgbaImage{}, {}, {}, 1, METRES_PER_UNIT);
    ASSERT_FALSE(empty);
    EXPECT_EQ(empty.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

GreyImage faceRamp() {
    GreyImage image{.m_width = 32, .m_height = 32, .m_pixels = {}};
    for (std::uint32_t row = 0; row < image.m_height; ++row) {
        for (std::uint32_t column = 0; column < image.m_width; ++column) {
            const double u = (static_cast<double>(column) + 0.5) / image.m_width;
            const double v = (static_cast<double>(row) + 0.5) / image.m_height;
            image.m_pixels.push_back(static_cast<std::uint16_t>(std::lround((0.25 + 0.5 * u + 0.25 * v) * 65535.0)));
        }
    }
    return image;
}

std::array<double, 2> slopes(const SurfaceTexel& texel) {
    return {-texel.m_normal[0] / texel.m_normal[2], texel.m_normal[1] / texel.m_normal[2]};
}

std::array<double, 2> reliefSlopes(const GreyImage& face, double wrinkles, float texelSpan, std::array<float, 2> uv) {
    auto shader = SkinShader::create(
        SkinLayers{.m_pores = 0.0, .m_wrinkles = wrinkles},
        regions(),
        {},
        SkinRelief{.m_face = &face, .m_faceHeight = 0.5},
        7,
        METRES_PER_UNIT);
    EXPECT_TRUE(shader);
    return shader ? slopes(shader.value()->shade(uv, texelSpan)) : std::array<double, 2>{};
}

TEST(SkinShaderTest, TheFaceReliefTakesThePlaceOfTheWrinklesAndTiltsTheNormalsByItsSlope) {
    const GreyImage ramp = faceRamp();
    const std::array<double, 2> aged = reliefSlopes(ramp, 1.0, 1.0f / 4096.0f, {0.125f, 0.4f});
    EXPECT_NEAR(aged[0], 0.5, 1.0e-3);
    EXPECT_NEAR(aged[1], 0.25, 1.0e-3);
    const std::array<double, 2> young = reliefSlopes(ramp, 0.0, 1.0f / 4096.0f, {0.125f, 0.4f});
    EXPECT_NEAR(young[0], 0.25, 1.0e-3);
    EXPECT_NEAR(young[1], 0.125, 1.0e-3);
    const std::array<double, 2> halfMouth = reliefSlopes(ramp, 1.0, 1.0f / 4096.0f, {0.5f, 0.4f});
    EXPECT_NEAR(halfMouth[0], 0.25, 1.0e-3);
    EXPECT_NEAR(halfMouth[1], 0.125, 1.0e-3);
}

TEST(SkinShaderTest, TheFaceReliefIsLeftOutWhereTheTextureIsTooCoarse) {
    const std::array<double, 2> coarse =
        reliefSlopes(faceRamp(), 0.0, 0.0016f / static_cast<float>(METRES_PER_UNIT), {0.125f, 0.4f});
    EXPECT_NEAR(coarse[0], 0.0, 1.0e-6);
    EXPECT_NEAR(coarse[1], 0.0, 1.0e-6);
}

TEST(SkinShaderTest, TheWrinklesStayWhereTheFaceReliefIsFlat) {
    GreyImage corner{.m_width = 256, .m_height = 256, .m_pixels = {}};
    corner.m_pixels.assign(256 * 256, 32768);
    corner.m_pixels[0] = 40000;
    auto plain =
        SkinShader::create(SkinLayers{.m_pores = 0.0, .m_wrinkles = 1.0}, regions(), {}, {}, 7, METRES_PER_UNIT);
    ASSERT_TRUE(plain);
    const float span = 1.0f / 4096.0f;
    for (int step = 0; step < 16; ++step) {
        const std::array<float, 2> uv{0.2f + 0.01f * static_cast<float>(step), 0.5f};
        const std::array<double, 2> expected = slopes(plain.value()->shade(uv, span));
        const std::array<double, 2> actual = reliefSlopes(corner, 1.0, span, uv);
        EXPECT_NEAR(actual[0], expected[0], 1.0e-4) << step;
        EXPECT_NEAR(actual[1], expected[1], 1.0e-4) << step;
    }
    const std::array<double, 2> covered = reliefSlopes(corner, 1.0, span, {0.01f, 0.01f});
    const std::array<double, 2> uncovered = slopes(plain.value()->shade({0.01f, 0.01f}, span));
    EXPECT_GT(std::abs(covered[0] - uncovered[0]) + std::abs(covered[1] - uncovered[1]), 1.0e-3);
}

GreyImage poreTile(double contrast) {
    GreyImage image{.m_width = 8, .m_height = 8, .m_pixels = {}};
    for (std::uint32_t index = 0; index < 64; ++index) {
        const double wave = std::sin(0.7 * static_cast<double>(index)) * std::cos(1.3 * static_cast<double>(index));
        image.m_pixels.push_back(static_cast<std::uint16_t>(std::lround((0.5 + contrast * wave) * 65535.0)));
    }
    return image;
}

std::vector<SurfaceTexel> poreTexels(const GreyImage& tile, std::uint32_t seed, float offset) {
    auto shader = SkinShader::create(
        SkinLayers{.m_pores = 1.0, .m_wrinkles = 0.0},
        regions(),
        {},
        SkinRelief{.m_pores = &tile, .m_poreTileMetres = 0.004},
        seed,
        METRES_PER_UNIT);
    EXPECT_TRUE(shader);
    std::vector<SurfaceTexel> texels;
    for (int step = 0; shader && step < 16; ++step) {
        const float u = 0.01f + offset + 0.00007f * static_cast<float>(step);
        texels.push_back(shader.value()->shade({u, 0.3f}, 0.00005f / static_cast<float>(METRES_PER_UNIT)));
    }
    return texels;
}

void expectSameNormals(const std::vector<SurfaceTexel>& a, const std::vector<SurfaceTexel>& b, float tolerance) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t index = 0; index < a.size(); ++index) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            EXPECT_NEAR(a[index].m_normal[axis], b[index].m_normal[axis], tolerance) << index;
        }
    }
}

TEST(SkinShaderTest, APoreTileTakesThePlaceOfThePoreNoiseAndRepeatsOverTheBody) {
    const GreyImage tile = poreTile(0.2);
    const std::vector<SurfaceTexel> texels = poreTexels(tile, 1, 0.0f);
    expectSameNormals(texels, poreTexels(tile, 7, 0.0f), NORMAL_TOLERANCE);
    expectSameNormals(texels, poreTexels(tile, 1, 0.004f / static_cast<float>(METRES_PER_UNIT)), 1.0e-3f);
    EXPECT_TRUE(std::any_of(texels.begin(), texels.end(), [](const SurfaceTexel& texel) {
        return texel.m_normal[2] < 1.0f - NORMAL_TOLERANCE;
    }));
}

TEST(SkinShaderTest, APoreTileTiltsTheNormalsTheSameWhateverItsContrast) {
    const GreyImage faint = poreTile(0.05);
    const GreyImage strong = poreTile(0.2);
    const std::vector<SurfaceTexel> texels = poreTexels(faint, 1, 0.0f);
    expectSameNormals(texels, poreTexels(strong, 1, 0.0f), 1.0e-3f);
}

double meanTilt(const SkinShader& shader) {
    double tilt = 0.0;
    for (int step = 0; step < 400; ++step) {
        const std::array<float, 2> uv{
            0.01f + 0.00013f * static_cast<float>(step % 20), 0.2f + 0.00017f * static_cast<float>(step / 20)};
        const std::array<double, 2> slope = slopes(shader.shade(uv, 0.00005f / static_cast<float>(METRES_PER_UNIT)));
        tilt += std::hypot(slope[0], slope[1]) / 400.0;
    }
    return tilt;
}

TEST(SkinShaderTest, APoreTileTiltsTheNormalsAboutAsMuchAsThePoreNoise) {
    const GreyImage tile = poreTile(0.05);
    const SkinLayers layers{.m_pores = 1.0, .m_wrinkles = 0.0};
    auto tiled = SkinShader::create(
        layers, regions(), {}, SkinRelief{.m_pores = &tile, .m_poreTileMetres = 0.004}, 1, METRES_PER_UNIT);
    auto noise = SkinShader::create(layers, regions(), {}, {}, 1, METRES_PER_UNIT);
    ASSERT_TRUE(tiled);
    ASSERT_TRUE(noise);
    const double ratio = meanTilt(*tiled.value()) / meanTilt(*noise.value());
    EXPECT_GT(ratio, 0.4);
    EXPECT_LT(ratio, 1.5);
}

TEST(SkinShaderTest, RefusesEmptyReliefImagesAFlatPoreTileAndReliefSizesThatAreNotPositive) {
    const GreyImage empty;
    const GreyImage flat{.m_width = 2, .m_height = 1, .m_pixels = {30000, 30000}};
    const GreyImage noRows{.m_width = 2, .m_height = 0, .m_pixels = {}};
    const GreyImage tile = poreTile(0.2);
    const GreyImage ramp = faceRamp();
    const auto refused = [](const SkinRelief& relief) {
        return !SkinShader::create(SkinLayers{}, regions(), {}, relief, 1, METRES_PER_UNIT);
    };
    EXPECT_TRUE(refused(SkinRelief{.m_face = &empty}));
    EXPECT_TRUE(refused(SkinRelief{.m_pores = &empty}));
    EXPECT_TRUE(refused(SkinRelief{.m_face = &noRows}));
    EXPECT_TRUE(refused(SkinRelief{.m_pores = &flat}));
    EXPECT_TRUE(refused(SkinRelief{.m_face = &ramp, .m_faceHeight = 0.0}));
    EXPECT_TRUE(refused(SkinRelief{.m_pores = &tile, .m_poreTileMetres = -1.0}));
    EXPECT_TRUE(refused(SkinRelief{.m_face = &ramp, .m_faceHeight = std::numeric_limits<double>::infinity()}));
    EXPECT_FALSE(refused(SkinRelief{.m_face = &ramp, .m_pores = &tile}));
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
