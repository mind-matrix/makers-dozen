#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "MakersDozen/Tools/Surface/DetailMaps.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr std::uint32_t TEXTURE_SIZE = 128;
constexpr std::uint32_t FLOW_SIZE = 32;
constexpr float STRIPES = 12.0f;

template <typename Brightness>
RgbaImage striped(const Brightness& brightness, float alpha) {
    RgbaImage image = makeImage(TEXTURE_SIZE, TEXTURE_SIZE, Colour{0.0f, 0.0f, 0.0f, alpha});
    for (std::uint32_t y = 0; y < TEXTURE_SIZE; ++y) {
        for (std::uint32_t x = 0; x < TEXTURE_SIZE; ++x) {
            const float value = brightness(static_cast<float>(x) / TEXTURE_SIZE, static_cast<float>(y) / TEXTURE_SIZE);
            setPixel(image, x, y, Colour{value, value, value, alpha});
        }
    }
    return image;
}

float stripe(float position) {
    return 0.5f + 0.5f * std::sin(2.0f * std::numbers::pi_v<float> * STRIPES * position);
}

TEST(StrandFlowTest, StrandsRunAlongStripesThatChangeOnlyAcrossThem) {
    const RgbaImage flow = strandFlow(striped([](float x, float) { return stripe(x); }, 1.0f), FLOW_SIZE);
    ASSERT_EQ(flow.m_width, FLOW_SIZE);
    ASSERT_EQ(flow.m_height, FLOW_SIZE);
    const Colour centre = pixel(flow, FLOW_SIZE / 2, FLOW_SIZE / 2);
    EXPECT_NEAR(centre[0], 0.5f, 0.03f);
    EXPECT_NEAR(centre[1], 1.0f, 0.03f);
    const RgbaImage across = strandFlow(striped([](float, float y) { return stripe(y); }, 1.0f), FLOW_SIZE);
    const Colour sideways = pixel(across, FLOW_SIZE / 2, FLOW_SIZE / 2);
    EXPECT_NEAR(std::abs(sideways[0] - 0.5f), 0.5f, 0.03f);
    EXPECT_NEAR(sideways[1], 0.5f, 0.03f);
}

TEST(StrandFlowTest, StrandsRisingToTheRightPointUpAndRightInTangentSpace) {
    const RgbaImage flow =
        strandFlow(striped([](float x, float y) { return stripe((x + y) * 0.5f); }, 1.0f), FLOW_SIZE);
    const Colour centre = pixel(flow, FLOW_SIZE / 2, FLOW_SIZE / 2);
    const float diagonal = 0.5f + 0.5f * std::numbers::sqrt2_v<float> * 0.5f;
    EXPECT_NEAR(centre[0], diagonal, 0.03f);
    EXPECT_NEAR(centre[1], diagonal, 0.03f);
    EXPECT_FLOAT_EQ(centre[2], 128.0f / 255.0f);
    EXPECT_FLOAT_EQ(centre[3], 1.0f);
}

TEST(StrandFlowTest, OfTheTwoWaysAlongAStrandTheOneTowardTheTopIsKept) {
    const RgbaImage flow =
        strandFlow(striped([](float x, float y) { return stripe((x - y) * 0.5f); }, 1.0f), FLOW_SIZE);
    const Colour centre = pixel(flow, FLOW_SIZE / 2, FLOW_SIZE / 2);
    const float diagonal = 0.5f * std::numbers::sqrt2_v<float> * 0.5f;
    EXPECT_NEAR(centre[0], 0.5f - diagonal, 0.03f);
    EXPECT_NEAR(centre[1], 0.5f + diagonal, 0.03f);
}

TEST(StrandFlowTest, TransparentTexelsShowNoDirectionAndStrandsDefaultToTheTop) {
    const RgbaImage flow = strandFlow(striped([](float, float y) { return stripe(y); }, 0.0f), FLOW_SIZE);
    const Colour centre = pixel(flow, FLOW_SIZE / 2, FLOW_SIZE / 2);
    EXPECT_FLOAT_EQ(centre[0], 128.0f / 255.0f);
    EXPECT_FLOAT_EQ(centre[1], 1.0f);
    EXPECT_EQ(strandFlow(RgbaImage{}, FLOW_SIZE).m_width, 0u);
    EXPECT_EQ(strandFlow(flow, 0).m_width, 0u);
}

TEST(WeaveNormalTileTest, RepeatsEveryTwoThreadsAndSoAcrossTheTilesEdges) {
    constexpr std::uint32_t SIZE = 128;
    constexpr std::uint32_t THREADS = 8;
    constexpr std::uint32_t PERIOD = SIZE / THREADS * 2;
    const RgbaImage tile = weaveNormalTile(SIZE, THREADS, 0.3f);
    ASSERT_EQ(tile.m_width, SIZE);
    for (std::uint32_t y = 0; y < SIZE; y += 7) {
        for (std::uint32_t x = 0; x + PERIOD < SIZE; x += 5) {
            const Colour a = pixel(tile, x, y);
            const Colour b = pixel(tile, x + PERIOD, y);
            const Colour c = pixel(tile, x, (y + PERIOD) % SIZE);
            for (std::size_t channel = 0; channel < 3; ++channel) {
                EXPECT_NEAR(a[channel], b[channel], 1.5f / 255.0f);
                EXPECT_NEAR(a[channel], c[channel], 1.5f / 255.0f);
            }
        }
    }
}

TEST(WeaveNormalTileTest, ThreadsTiltTheNormalAcrossThemAndLieFlatWhereTheyCrossOnTop) {
    constexpr std::uint32_t SIZE = 64;
    constexpr std::uint32_t THREADS = 4;
    const RgbaImage tile = weaveNormalTile(SIZE, THREADS, 0.3f);
    float flattest = 1.0f;
    float steepest = 1.0f;
    for (std::uint32_t y = 0; y < SIZE; ++y) {
        for (std::uint32_t x = 0; x < SIZE; ++x) {
            const Colour normal = pixel(tile, x, y);
            steepest = std::min(steepest, normal[2]);
        }
    }
    const Colour crossing = pixel(tile, SIZE / THREADS / 2, SIZE / THREADS / 2);
    flattest = crossing[2];
    EXPECT_LT(steepest, 0.9f);
    EXPECT_GT(flattest, 0.98f);
    const Colour leftOfThread = pixel(tile, 4, SIZE / THREADS / 2);
    EXPECT_LT(leftOfThread[0], 0.45f);
    const Colour goingUnder = pixel(tile, SIZE / THREADS / 2, SIZE / THREADS);
    EXPECT_LT(goingUnder[1], 0.45f);
}

TEST(WeaveNormalTileTest, AnOddCountOfThreadsIsRoundedUpSoTheTileStillRepeats) {
    const RgbaImage odd = weaveNormalTile(64, 3, 0.3f);
    const RgbaImage even = weaveNormalTile(64, 4, 0.3f);
    EXPECT_EQ(odd.m_pixels, even.m_pixels);
}

TEST(WeaveNormalTileTest, NoDepthOrTooFewThreadsGiveAFlatTile) {
    for (const RgbaImage& tile : {weaveNormalTile(16, 4, 0.0f), weaveNormalTile(16, 1, 0.3f)}) {
        ASSERT_EQ(tile.m_width, 16u);
        for (std::uint32_t y = 0; y < 16; ++y) {
            for (std::uint32_t x = 0; x < 16; ++x) {
                EXPECT_NEAR(pixel(tile, x, y)[2], 1.0f, 1.0f / 255.0f);
            }
        }
    }
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
