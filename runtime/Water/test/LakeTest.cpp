#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "MakersDozen/Water/Lake.h"

namespace MakersDozen::Water {
namespace {

using Junk::Core::Vec3;

constexpr Weather BREEZE{.m_waves = 0.3f, .m_wind = {5.0f, 0.0f, 0.0f}, .m_gusts = 0.25f};

TEST(LakeTest, BlowsInGusts) {
    Lake lake(BREEZE);
    float least = 100.0f;
    float most = 0.0f;
    float veered = 0.0f;
    for (int second = 0; second < 120; ++second) {
        lake.advance(1.0f);
        const Vec3 wind = lake.wind();
        least = std::min(least, length(wind));
        most = std::max(most, length(wind));
        veered = std::max(veered, std::abs(std::atan2(wind.z, wind.x)));
        EXPECT_EQ(wind.y, 0.0f);
    }
    EXPECT_NEAR(least, 3.75f, 0.4f);
    EXPECT_NEAR(most, 6.25f, 0.4f);
    EXPECT_GT(veered, 0.01f);
    EXPECT_LT(veered, 0.1f);
}

TEST(LakeTest, BlowsEvenlyWithoutGusts) {
    Lake lake({.m_wind = {0.0f, 0.0f, 6.0f}, .m_gusts = 0.0f});
    lake.advance(17.0f);
    EXPECT_NEAR(lake.wind().z, 6.0f, 1.0e-4f);
    EXPECT_NEAR(lake.wind().x, 0.0f, 1.0e-4f);
}

TEST(LakeTest, MovesItsWaves) {
    Lake lake(BREEZE);
    const float before = lake.at(3.0f, 4.0f).m_height;
    lake.advance(0.8f);
    EXPECT_FLOAT_EQ(lake.seconds(), 0.8f);
    EXPECT_NE(lake.at(3.0f, 4.0f).m_height, before);
    EXPECT_EQ(lake.at(3.0f, 4.0f).m_height, lake.waves().at(3.0f, 4.0f, 0.8f).m_height);
}

TEST(LakeTest, CanChangeItsWeather) {
    Lake lake(BREEZE);
    lake.setWeather({.m_waves = 0.0f, .m_wind = {0.0f, 0.0f, -8.0f}, .m_gusts = 0.0f});
    EXPECT_EQ(lake.at(3.0f, 4.0f).m_height, 0.0f);
    EXPECT_LT(lake.wind().z, -7.9f);
    EXPECT_EQ(lake.weather().m_wind.z, -8.0f);
}

TEST(LakeTest, SaysWhenItsWakesChange) {
    Lake lake(BREEZE);
    lake.advance(1.0f);
    EXPECT_EQ(lake.revision(), 0U);
    lake.wakes().push({}, 0.8f, 0.2f, 0.4f);
    lake.advance(0.1f);
    EXPECT_EQ(lake.revision(), 1U);
}

TEST(LakeTest, LetsItsSprayFly) {
    Lake lake(BREEZE);
    lake.spray().toss({}, {0.0f, 5.0f, 0.0f}, 0.1f, 4.0f);
    lake.advance(0.1f);
    ASSERT_EQ(lake.spray().puffs().size(), 4U);
    EXPECT_GT(lake.spray().puffs().front().m_at.y, 0.1f);
}

}  // namespace
}  // namespace MakersDozen::Water
