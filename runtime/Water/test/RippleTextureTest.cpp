#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>

#include "RippleTexture.h"

namespace MakersDozen::Water {
namespace {

constexpr std::size_t SIDE = RippleTexture::SIDE;

class RippleTextureTest : public testing::Test {
protected:
    /// The part `part` of the texel at `column` and `row` of the finest level.
    [[nodiscard]] int at(std::size_t column, std::size_t row, std::size_t part) const {
        return m_ripples.level(0)[row * SIDE + column][part];
    }

    RippleTexture m_ripples;
};

TEST_F(RippleTextureTest, HasHalfTheSideAtEachLevel) {
    for (std::size_t level = 0; level < RippleTexture::LEVELS; ++level) {
        EXPECT_EQ(m_ripples.level(level).size(), (SIDE >> level) * (SIDE >> level));
    }
}

TEST_F(RippleTextureTest, IsLevelAltogether) {
    for (std::size_t part = 0; part < 3; ++part) {
        long sum = 0;
        int least = 255;
        int most = 0;
        for (const RippleTexture::Texel& texel : m_ripples.level(0)) {
            sum += texel[part];
            least = std::min(least, int{texel[part]});
            most = std::max(most, int{texel[part]});
        }
        EXPECT_NEAR(static_cast<double>(sum) / static_cast<double>(SIDE * SIDE), 128.0, 1.5);
        EXPECT_LT(least, 90);
        EXPECT_GT(most, 165);
    }
}

TEST_F(RippleTextureTest, RepeatsWithoutASeam) {
    for (std::size_t part = 0; part < 4; ++part) {
        int within = 0;
        int across = 0;
        for (std::size_t along = 0; along < SIDE; ++along) {
            for (std::size_t column = 0; column + 1 < SIDE; ++column) {
                within = std::max(within, std::abs(at(column + 1, along, part) - at(column, along, part)));
                within = std::max(within, std::abs(at(along, column + 1, part) - at(along, column, part)));
            }
            across = std::max(across, std::abs(at(0, along, part) - at(SIDE - 1, along, part)));
            across = std::max(across, std::abs(at(along, 0, part) - at(along, SIDE - 1, part)));
        }
        EXPECT_LE(across, within);
    }
}

TEST_F(RippleTextureTest, LeansTheWayItRises) {
    double agreeing = 0.0;
    double slopes = 0.0;
    double rises = 0.0;
    for (std::size_t row = 0; row < SIDE; ++row) {
        for (std::size_t column = 1; column + 1 < SIDE; ++column) {
            const double slope = at(column, row, 0) - 128;
            const double rise = at(column + 1, row, 2) - at(column - 1, row, 2);
            agreeing += slope * rise;
            slopes += slope * slope;
            rises += rise * rise;
        }
    }
    EXPECT_GT(agreeing / std::sqrt(slopes * rises), 0.7);
}

}  // namespace
}  // namespace MakersDozen::Water
