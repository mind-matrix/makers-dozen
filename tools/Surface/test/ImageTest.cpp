#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "MakersDozen/Tools/Surface/Image.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr float CHANNEL_TOLERANCE = 1.0f / 255.0f;
constexpr double GREY_TOLERANCE = 1e-9;
constexpr std::uint16_t EIGHT_BIT_GREY = 51;
constexpr std::uint16_t WIDENED_GREY = 51 * 257;

std::vector<std::byte> greyPng() {
    const std::vector<unsigned> bytes{
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
        0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x02, 0x10, 0x00, 0x00, 0x00, 0x00, 0xe8, 0x8f, 0xe5,
        0x85, 0x00, 0x00, 0x00, 0x16, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x60, 0x60, 0x60, 0x7e,
        0xf1, 0xff, 0x3f, 0x03, 0xa3, 0xce, 0x1c, 0x07, 0x06, 0x76, 0x00, 0x1e, 0x47, 0x03, 0xfa, 0x7c,
        0x47, 0x01, 0x28, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
    std::vector<std::byte> png;
    for (const unsigned value : bytes) {
        png.push_back(static_cast<std::byte>(value));
    }
    return png;
}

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

TEST(ImageTest, DecodesASixteenBitGreyPngKeepingEveryBit) {
    const auto decoded = decodeGreyImage(greyPng());
    ASSERT_TRUE(decoded) << decoded.error().m_message;
    EXPECT_EQ(decoded.value().m_width, 3u);
    EXPECT_EQ(decoded.value().m_height, 2u);
    EXPECT_EQ(decoded.value().m_pixels, (std::vector<std::uint16_t>{0, 1000, 65535, 300, 40000, 7}));
}

TEST(ImageTest, WidensAnEightBitImageToSixteenBitGrey) {
    const float grey = static_cast<float>(EIGHT_BIT_GREY) / 255.0f;
    const auto encoded = encodePng(makeImage(2, 1, Colour{grey, grey, grey, 1.0f}));
    ASSERT_TRUE(encoded) << encoded.error().m_message;
    const auto decoded = decodeGreyImage(encoded.value());
    ASSERT_TRUE(decoded) << decoded.error().m_message;
    EXPECT_EQ(decoded.value().m_pixels, (std::vector<std::uint16_t>{WIDENED_GREY, WIDENED_GREY}));
}

TEST(ImageTest, DecodeGreyRefusesBytesThatAreNoImage) {
    const std::vector<std::byte> bytes(16, std::byte{0x42});
    const auto decoded = decodeGreyImage(bytes);
    ASSERT_FALSE(decoded);
    EXPECT_EQ(decoded.error().m_code, Common::ToolErrorCode::INVALID_DATA);
}

TEST(ImageTest, GreySamplingBlendsPixelCentresAndClampsOrWrapsAtEdges) {
    const GreyImage row{.m_width = 2, .m_height = 1, .m_pixels = {0, 65535}};
    EXPECT_NEAR(sampleGrey(row, 0.5, 0.5, false), 0.5, GREY_TOLERANCE);
    EXPECT_NEAR(sampleGrey(row, 0.375, 0.5, false), 0.25, GREY_TOLERANCE);
    EXPECT_NEAR(sampleGrey(row, 0.0, 0.5, false), 0.0, GREY_TOLERANCE);
    EXPECT_NEAR(sampleGrey(row, 1.0, 0.5, false), 1.0, GREY_TOLERANCE);
    EXPECT_NEAR(sampleGrey(row, 0.0, 0.5, true), 0.5, GREY_TOLERANCE);
    EXPECT_NEAR(sampleGrey(row, 1.0, 0.5, true), 0.5, GREY_TOLERANCE);
    EXPECT_NEAR(sampleGrey(row, 0.125, 0.5, true), 0.25, GREY_TOLERANCE);
    EXPECT_NEAR(sampleGrey(row, 2.25, 0.5, true), sampleGrey(row, 0.25, 0.5, true), GREY_TOLERANCE);
    EXPECT_NEAR(sampleGrey(row, -0.75, 0.5, true), sampleGrey(row, 0.25, 0.5, true), GREY_TOLERANCE);
    const GreyImage column{.m_width = 1, .m_height = 2, .m_pixels = {0, 65535}};
    EXPECT_NEAR(sampleGrey(column, 0.5, 0.375, false), 0.25, GREY_TOLERANCE);
    EXPECT_NEAR(sampleGrey(column, 0.5, 0.0, true), 0.5, GREY_TOLERANCE);
    const GreyImage square{.m_width = 3, .m_height = 3, .m_pixels = {0, 0, 65535, 0, 0, 0, 0, 0, 0}};
    EXPECT_NEAR(sampleGrey(square, 2.0, 0.0, false), 1.0, GREY_TOLERANCE);
    EXPECT_NEAR(sampleGrey(square, -1.0, 2.0, false), 0.0, GREY_TOLERANCE);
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
