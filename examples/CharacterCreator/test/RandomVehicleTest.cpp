#include <gtest/gtest.h>

#include <cstdint>
#include <random>
#include <set>

#include "RandomVehicle.h"

namespace MakersDozen::CharacterCreator {
namespace {

using Vehicles::BodyStyle;
using Vehicles::VehicleRecipe;

constexpr auto STYLES = static_cast<std::uint32_t>(BodyStyle::COUNT);

TEST(RandomVehicleTest, BringsEveryStyleInTheEnd) {
    std::mt19937 random{1};
    std::set<BodyStyle> styles;
    for (int tries = 0; tries < 1000; ++tries) {
        styles.insert(randomVehicle(random).m_body);
    }
    EXPECT_EQ(styles.size(), STYLES);
}

TEST(RandomVehicleTest, NeverBringsTheLastStyle) {
    std::mt19937 random{1};
    BodyStyle last = BodyStyle::SALOON;
    for (int tries = 0; tries < 500; ++tries) {
        const BodyStyle next = randomVehicle(random, last).m_body;
        EXPECT_NE(next, last);
        last = next;
    }
}

TEST(RandomVehicleTest, DoesNotPaintAllOfAStyleAlike) {
    std::mt19937 random{1};
    for (std::uint32_t style = 0; style < STYLES; ++style) {
        const VehicleRecipe first = randomVehicleOf(static_cast<BodyStyle>(style), random);
        EXPECT_EQ(first.m_body, static_cast<BodyStyle>(style));
        bool isAlike = true;
        for (int tries = 0; tries < 12; ++tries) {
            isAlike = isAlike && randomVehicleOf(static_cast<BodyStyle>(style), random) == first;
        }
        EXPECT_FALSE(isAlike) << "style " << style;
    }
}

}  // namespace
}  // namespace MakersDozen::CharacterCreator
