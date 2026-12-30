#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "MakersDozen/Water/WaveField.h"

namespace MakersDozen::Water {
namespace {

using Junk::Core::Vec3;
using Junk::Core::Vec4;

constexpr Vec3 WIND{3.0f, 0.0f, 4.0f};

TEST(WaveFieldTest, LiesStillWithoutWaves) {
    const WaveField still(0.0f, WIND);
    const WavePoint point = still.at(13.0f, -7.0f, 5.0f);
    EXPECT_EQ(still.height(), 0.0f);
    EXPECT_EQ(point.m_height, 0.0f);
    EXPECT_EQ(point.m_rise, 0.0f);
    EXPECT_EQ(point.m_normal.y, 1.0f);
}

TEST(WaveFieldTest, StaysWithinItsHeight) {
    constexpr float HEIGHT = 0.6f;
    const WaveField waves(HEIGHT, WIND);
    float lowest = 0.0f;
    float highest = 0.0f;
    for (int step = 0; step < 20000; ++step) {
        const auto number = static_cast<float>(step);
        const float height = waves.at(0.37f * number, 0.61f * number, 0.05f * number).m_height;
        lowest = std::min(lowest, height);
        highest = std::max(highest, height);
    }
    EXPECT_GE(lowest, -0.5f * HEIGHT);
    EXPECT_LE(highest, 0.5f * HEIGHT);
    EXPECT_GT(highest - lowest, 0.7f * HEIGHT);
}

TEST(WaveFieldTest, RisesAndLeansAsItMoves) {
    constexpr float STEP = 0.005f;
    const WaveField waves(0.5f, WIND);
    for (int place = 0; place < 60; ++place) {
        const float x = 1.7f * static_cast<float>(place);
        const float z = -2.9f * static_cast<float>(place);
        const float seconds = 0.4f * static_cast<float>(place);
        const WavePoint point = waves.at(x, z, seconds);
        const float rise =
            (waves.at(x, z, seconds + STEP).m_height - waves.at(x, z, seconds - STEP).m_height) / (2.0f * STEP);
        const float alongX =
            (waves.at(x + STEP, z, seconds).m_height - waves.at(x - STEP, z, seconds).m_height) / (2.0f * STEP);
        const float alongZ =
            (waves.at(x, z + STEP, seconds).m_height - waves.at(x, z - STEP, seconds).m_height) / (2.0f * STEP);
        EXPECT_NEAR(point.m_rise, rise, 0.01f);
        EXPECT_NEAR(-point.m_normal.x / point.m_normal.y, alongX, 0.01f);
        EXPECT_NEAR(-point.m_normal.z / point.m_normal.y, alongZ, 0.01f);
    }
}

TEST(WaveFieldTest, RunsWithTheWind) {
    for (const Vec4& train : WaveField(0.5f, WIND).trains(0.0f)) {
        EXPECT_GT(train.x * WIND.x + train.y * WIND.z, 0.0f);
    }
    const Vec4 before = WaveField(0.5f, WIND).trains(0.0f)[0];
    const Vec4 after = WaveField(0.5f, WIND).trains(0.1f)[0];
    EXPECT_LT(after.w, before.w);
}

TEST(WaveFieldTest, IsTheSumOfItsTrains) {
    const WaveField waves(0.4f, WIND);
    constexpr float SECONDS = 700.0f;
    for (const Vec3& place : {Vec3{}, Vec3{12.0f, 0.0f, 3.0f}, Vec3{-41.0f, 0.0f, 77.0f}}) {
        float height = 0.0f;
        for (const Vec4& train : waves.trains(SECONDS)) {
            height += train.z * std::sin(train.x * place.x + train.y * place.z + train.w);
        }
        EXPECT_NEAR(waves.at(place.x, place.z, SECONDS).m_height, height, 1.0e-4f);
    }
}

TEST(WaveFieldTest, HasLongerWavesTheHigherTheyAre) {
    const Vec4 low = WaveField(0.1f, WIND).trains(0.0f)[0];
    const Vec4 high = WaveField(1.0f, WIND).trains(0.0f)[0];
    EXPECT_LT(std::hypot(high.x, high.y), 0.5f * std::hypot(low.x, low.y));
}

}  // namespace
}  // namespace MakersDozen::Water
