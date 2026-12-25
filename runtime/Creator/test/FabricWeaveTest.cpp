#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "MakersDozen/Creator/FabricWeave.h"

namespace MakersDozen::Creator {
namespace {

constexpr std::size_t CHANNELS = 4;

/// The mean difference between the light on the columns `left` and `right` of `tile`.
[[nodiscard]] double step(const ColourImage& tile, std::uint32_t left, std::uint32_t right) {
    double sum = 0.0;
    for (std::uint32_t row = 0; row < tile.m_height; ++row) {
        const auto light = [&](std::uint32_t column) {
            return static_cast<int>(tile.m_texels[(std::size_t{row} * tile.m_width + column) * CHANNELS + 2]);
        };
        sum += std::abs(light(left) - light(right));
    }
    return sum / tile.m_height;
}

class EveryFabricTest : public ::testing::TestWithParam<std::uint32_t> {};

TEST_P(EveryFabricTest, RepeatsWithoutASeam) {
    const ColourImage tile = weaveTile(static_cast<Fabric>(GetParam()));
    double most = 0.0;
    for (std::uint32_t column = 0; column + 1 < tile.m_width; ++column) {
        most = std::max(most, step(tile, column, column + 1));
    }

    EXPECT_LE(step(tile, tile.m_width - 1, 0), most);
}

TEST_P(EveryFabricTest, LeansNoWayOnTheWhole) {
    const ColourImage tile = weaveTile(static_cast<Fabric>(GetParam()));
    double right = 0.0;
    double up = 0.0;
    for (std::size_t at = 0; at < tile.m_texels.size(); at += CHANNELS) {
        right += tile.m_texels[at];
        up += tile.m_texels[at + 1];
    }
    const double count = static_cast<double>(tile.m_texels.size() / CHANNELS);

    EXPECT_NEAR(right / count, 127.5, 3.0);
    EXPECT_NEAR(up / count, 127.5, 3.0);
}

TEST_P(EveryFabricTest, FadesToOneToneFromAfar) {
    const std::vector<ColourImage> levels = weaveLevels(static_cast<Fabric>(GetParam()));
    ASSERT_GT(levels.size(), 5u);
    EXPECT_EQ(levels.back().m_width, 1u);

    const ColourImage& far = levels[5];
    for (std::size_t at = 0; at < far.m_texels.size(); ++at) {
        EXPECT_NEAR(far.m_texels[at], levels.back().m_texels[at % CHANNELS], 1);
    }
}

INSTANTIATE_TEST_SUITE_P(Fabrics, EveryFabricTest, ::testing::Range(0u, static_cast<std::uint32_t>(Fabric::COUNT)));

}  // namespace
}  // namespace MakersDozen::Creator
