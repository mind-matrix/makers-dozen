#include <gtest/gtest.h>

#include <cmath>

#include "MakersDozen/Tools/Surface/GarmentShader.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr float TOLERANCE = 0.01f;
constexpr std::array<float, 2> CENTRE{0.5f, 0.5f};

Garment plainGarment() {
    Garment garment;
    garment.m_colour = {1.0f, 0.5f, 0.0f, 1.0f};
    garment.m_roughness = 0.3f;
    return garment;
}

TEST(GarmentShaderTest, AGarmentWithoutMapsIsFlatOpenAndAsRoughAsItsMaterial) {
    const Garment garment = plainGarment();
    const GarmentShader shader(garment);
    const SurfaceTexel texel = shader.shade(CENTRE, 0.01f);
    EXPECT_FLOAT_EQ(texel.m_baseColour[0], 1.0f);
    EXPECT_NEAR(texel.m_baseColour[1], 0.214f, 0.001f);
    EXPECT_EQ(texel.m_normal, (std::array<float, 3>{0.0f, 0.0f, 1.0f}));
    EXPECT_FLOAT_EQ(texel.m_occlusion, 1.0f);
    EXPECT_FLOAT_EQ(texel.m_roughness, 0.3f);
}

TEST(GarmentShaderTest, DecodesAndNormalisesTheNormalMap) {
    Garment garment = plainGarment();
    garment.m_normalMap = makeImage(4, 4, Colour{1.0f, 0.5f, 1.0f, 1.0f});
    const GarmentShader shader(garment);
    const SurfaceTexel texel = shader.shade(CENTRE, 0.01f);
    const float half = std::sqrt(0.5f);
    EXPECT_NEAR(texel.m_normal[0], half, TOLERANCE);
    EXPECT_NEAR(texel.m_normal[1], 0.0f, TOLERANCE);
    EXPECT_NEAR(texel.m_normal[2], half, TOLERANCE);
}

TEST(GarmentShaderTest, ReadsOcclusionFromTheRedChannelOfTheOcclusionMap) {
    Garment garment = plainGarment();
    garment.m_occlusionMap = makeImage(4, 4, Colour{0.25f, 0.9f, 0.9f, 1.0f});
    const GarmentShader shader(garment);
    EXPECT_NEAR(shader.shade(CENTRE, 0.01f).m_occlusion, 0.25f, TOLERANCE);
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
