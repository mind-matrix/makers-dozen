#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <vector>

#include "MakersDozen/Creator/DirectionMap.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

[[nodiscard]] Vec3 wayOf(float turnDegrees, float riseDegrees) {
    const float turn = turnDegrees * std::numbers::pi_v<float> / 180.0f;
    const float rise = riseDegrees * std::numbers::pi_v<float> / 180.0f;
    return {std::sin(turn) * std::cos(rise), std::sin(rise), std::cos(turn) * std::cos(rise)};
}

/// How high every direction points, held for the middle of each cell.
[[nodiscard]] DirectionMap heights() {
    std::vector<float> values(DirectionMap::CELLS);
    for (float rise = -87.5f; rise < 90.0f; rise += 5.0f) {
        for (float turn = 2.5f; turn < 360.0f; turn += 5.0f) {
            values[DirectionMap::cellOf(wayOf(turn, rise))] = wayOf(turn, rise).y;
        }
    }
    return DirectionMap(std::move(values));
}

TEST(DirectionMapTest, EachDirectionHasItsCell) {
    std::vector<int> hits(DirectionMap::CELLS);
    for (float rise = -87.5f; rise < 90.0f; rise += 5.0f) {
        for (float turn = 2.5f; turn < 360.0f; turn += 5.0f) {
            ++hits[DirectionMap::cellOf(wayOf(turn, rise))];
        }
    }
    EXPECT_EQ(hits, std::vector<int>(DirectionMap::CELLS, 1));
}

TEST(DirectionMapTest, BlendsBetweenItsCells) {
    const DirectionMap map = heights();
    for (const float turn : {0.0f, 1.0f, 47.0f, 180.0f, 263.0f, 359.0f}) {
        for (const float rise : {-60.0f, -13.0f, 0.0f, 28.0f, 71.0f}) {
            EXPECT_NEAR(map.at(wayOf(turn, rise) * 0.3f), wayOf(turn, rise).y, 0.01f);
        }
    }
}

TEST(DirectionMapTest, BlendsNoMoreThanTheCellsAroundADirection) {
    for (const float turn : {0.0f, 1.0f, 47.0f, 180.0f, 263.0f, 359.0f}) {
        for (const float rise : {-89.0f, -60.0f, 0.0f, 28.0f, 88.0f}) {
            std::vector<float> values(DirectionMap::CELLS, 1.0f);
            for (const std::size_t cell : DirectionMap::cellsAround(wayOf(turn, rise))) {
                values[cell] = 0.0f;
            }
            EXPECT_EQ(DirectionMap(std::move(values)).at(wayOf(turn, rise)), 0.0f);
        }
    }
}

TEST(DirectionMapTest, HoldsForTheEndsToo) {
    const DirectionMap map = heights();

    EXPECT_NEAR(map.at({0.0f, 1.0f, 0.0f}), 1.0f, 0.01f);
    EXPECT_NEAR(map.at({0.0f, -1.0f, 0.0f}), -1.0f, 0.01f);
}

}  // namespace
}  // namespace MakersDozen::Creator
