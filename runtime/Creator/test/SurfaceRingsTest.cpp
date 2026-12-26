#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

#include "MakersDozen/Creator/SurfaceRings.h"

namespace MakersDozen::Creator {
namespace {

/// A strip of triangles between two rows of six points: 0 to 5 and 6 to 11.
class SurfaceRingsTest : public testing::Test {
protected:
    [[nodiscard]] static SurfaceRings strip() {
        std::vector<std::uint32_t> corners;
        for (std::uint32_t column = 0; column < 5; ++column) {
            const std::uint32_t below = column + 6;
            corners.insert(corners.end(), {column, below, column + 1, column + 1, below, below + 1});
        }
        return {12, corners};
    }
};

TEST_F(SurfaceRingsTest, TakesTheRingsNextToWhatIsNotChosen) {
    std::vector<bool> chosen(12, true);
    chosen[0] = false;
    chosen[6] = false;

    strip().shrink(chosen, 2);

    EXPECT_EQ(
        chosen, (std::vector<bool>{false, false, false, true, true, true, false, false, false, true, true, true}));
}

TEST_F(SurfaceRingsTest, KeepsAllWhenEverythingIsChosen) {
    std::vector<bool> chosen(12, true);

    strip().shrink(chosen, 3);

    EXPECT_EQ(chosen, std::vector<bool>(12, true));
}

TEST_F(SurfaceRingsTest, KeepsAllForNoRings) {
    std::vector<bool> chosen(12, false);
    chosen[4] = true;

    strip().shrink(chosen, 0);

    EXPECT_TRUE(chosen[4]);
}

TEST_F(SurfaceRingsTest, GetsDeeperWithEveryEdgeInwards) {
    std::vector<bool> chosen(12, true);
    chosen[0] = false;
    chosen[6] = false;

    const std::vector<float> depths = strip().depths(chosen, 4);

    EXPECT_EQ(depths, (std::vector<float>{0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 1.0f, 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 1.0f}));
}

TEST_F(SurfaceRingsTest, KnowsThePointsNextToEach) {
    const SurfaceRings rings = strip();

    const std::span<const std::uint32_t> beside = rings.neighbours(0);
    std::vector<std::uint32_t> sorted(beside.begin(), beside.end());
    std::ranges::sort(sorted);

    EXPECT_EQ(sorted, (std::vector<std::uint32_t>{1, 6}));
}

}  // namespace
}  // namespace MakersDozen::Creator
