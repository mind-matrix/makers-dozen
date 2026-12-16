#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <vector>

#include "MakersDozen/Tools/Surface/Image.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr float CHANNEL_TOLERANCE = 1.0f / 255.0f;

TEST(ImageTest, PngRoundTripKeepsEveryPixel) {
    RgbaImage image = makeImage(3, 2, Colour{0.0f, 0.0f, 0.0f, 1.0f});
    setPixel(image, 0, 0, Colour{1.0f, 0.0f, 0.0f, 1.0f});
    setPixel(image, 2, 1, Colour{0.2f, 0.4f, 0.6f, 0.8f});
    setPixel(image, 1, 0, Colour{0.2f, 0.2f, 0.2f, 1.0f});
    EXPECT_EQ(image.m_pixels[(0 * 3 + 1) * RGBA_CHANNELS], 51u);
    const auto encoded = encodePng(image);
    ASSERT_TRUE(encoded) << encoded.error().m_message;
    const auto decoded = decodeImage(encoded.value());
    ASSERT_TRUE(decoded) << decoded.error().m_message;
    EXPECT_EQ(decoded.value().m_width, 3u);
    EXPECT_EQ(decoded.value().m_height, 2u);
    EXPECT_EQ(decoded.value().m_pixels, image.m_pixels);
}

TEST(ImageTest, DecodeRefusesBytesThatAreNoImage) {
    const std::vector<std::byte> bytes(16, std::byte{0x42});
    const auto decoded = decodeImage(bytes);
    ASSERT_FALSE(decoded);
    EXPECT_EQ(decoded.error().m_code, Common::ToolErrorCode::INVALID_DATA);
}

TEST(ImageTest, EncodeRefusesAnImageWhosePixelsDisagreeWithItsSize) {
    RgbaImage image = makeImage(2, 2, Colour{});
    image.m_pixels.pop_back();
    const auto encoded = encodePng(image);
    ASSERT_FALSE(encoded);
    EXPECT_EQ(encoded.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
    EXPECT_FALSE(encodePng(RgbaImage{}));
}

TEST(ImageTest, SetPixelClampsAndRounds) {
    RgbaImage image = makeImage(1, 1, Colour{});
    setPixel(image, 0, 0, Colour{-0.5f, 2.0f, 0.5f, 1.0f});
    EXPECT_EQ(image.m_pixels, (std::vector<std::uint8_t>{0, 255, 128, 255}));
}

TEST(ImageTest, BilinearSamplingBlendsPixelCentresAndClampsAtEdges) {
    RgbaImage image = makeImage(2, 1, Colour{0.0f, 0.0f, 0.0f, 1.0f});
    setPixel(image, 1, 0, Colour{1.0f, 1.0f, 1.0f, 1.0f});
    EXPECT_NEAR(sampleBilinear(image, 0.5f, 0.5f)[0], 0.5f, CHANNEL_TOLERANCE);
    EXPECT_NEAR(sampleBilinear(image, 0.25f, 0.5f)[0], 0.0f, CHANNEL_TOLERANCE);
    EXPECT_NEAR(sampleBilinear(image, 0.75f, 0.5f)[0], 1.0f, CHANNEL_TOLERANCE);
    EXPECT_NEAR(sampleBilinear(image, -3.0f, 0.5f)[0], 0.0f, CHANNEL_TOLERANCE);
    EXPECT_NEAR(sampleBilinear(image, 4.0f, 7.0f)[0], 1.0f, CHANNEL_TOLERANCE);
}

TEST(ImageTest, SrgbConversionsMatchTheStandardCurve) {
    EXPECT_NEAR(srgbToLinear(0.5f), 0.214041f, 1.0e-5f);
    EXPECT_NEAR(srgbToLinear(0.02f), 0.02f / 12.92f, 1.0e-7f);
    EXPECT_NEAR(linearToSrgb(0.214041f), 0.5f, 1.0e-5f);
    EXPECT_NEAR(linearToSrgb(0.001f), 0.01292f, 1.0e-7f);
    EXPECT_FLOAT_EQ(linearToSrgb(1.0f), 1.0f);
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
