#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>

#include "MakersDozen/Water/Spray.h"

namespace MakersDozen::Water {
namespace {

using Junk::Core::Vec3;

constexpr Vec3 UPWARDS{0.0f, 5.0f, 0.0f};
constexpr float SIZE = 0.1f;

TEST(SprayTest, AddsUpWhatIsLessThanAPuff) {
    Spray spray;
    for (int part = 0; part < 9; ++part) {
        spray.toss({}, UPWARDS, SIZE, 0.3f);
    }
    EXPECT_EQ(spray.puffs().size(), 2U);
    spray.toss({}, UPWARDS, SIZE, -5.0f);
    spray.toss({}, UPWARDS, SIZE, 0.4f);
    EXPECT_EQ(spray.puffs().size(), 3U);
}

TEST(SprayTest, ThrowsPuffsThatDiffer) {
    Spray spray;
    const Vec3 place{4.0f, 1.0f, -2.0f};
    spray.toss(place, UPWARDS, SIZE, 100.0f);
    ASSERT_EQ(spray.puffs().size(), 100U);
    const auto [smallest, largest] = std::ranges::minmax(spray.puffs(), {}, &Puff::m_size);
    EXPECT_GT(smallest.m_size, 0.4f * SIZE);
    EXPECT_LT(largest.m_size, 1.6f * SIZE);
    EXPECT_GT(largest.m_size, 1.3f * smallest.m_size);
    for (const Puff& puff : spray.puffs()) {
        EXPECT_LT(length(puff.m_at - place), SIZE);
        EXPECT_GT(puff.m_velocity.y, 0.5f * UPWARDS.y);
        EXPECT_GE(puff.m_variety, 0.0f);
        EXPECT_LT(puff.m_variety, 1.0f);
        EXPECT_GT(puff.m_life, 0.0f);
    }
}

TEST(SprayTest, FallsBack) {
    Spray spray;
    spray.toss({}, UPWARDS, SIZE, 20.0f);
    spray.advance(0.1f, {});
    for (const Puff& puff : spray.puffs()) {
        EXPECT_GT(puff.m_at.y, 0.1f);
        EXPECT_LT(puff.m_velocity.y, 0.95f * UPWARDS.y);
        EXPECT_FLOAT_EQ(puff.m_age, 0.1f);
    }
    for (int step = 0; step < 60; ++step) {
        spray.advance(1.0f / 60.0f, {});
    }
    EXPECT_TRUE(spray.puffs().empty());
}

TEST(SprayTest, IsGoneBelowTheWater) {
    Spray spray;
    spray.toss({0.0f, -2.0f, 0.0f}, {}, SIZE, 3.0f);
    spray.advance(0.01f, {});
    EXPECT_TRUE(spray.puffs().empty());
}

TEST(SprayTest, DriftsWithTheWind) {
    Spray calm;
    Spray windy;
    for (Spray* const spray : {&calm, &windy}) {
        spray->toss({}, UPWARDS, SIZE, 1.0f);
    }
    for (int step = 0; step < 20; ++step) {
        calm.advance(0.01f, {});
        windy.advance(0.01f, {8.0f, 0.0f, 0.0f});
    }
    ASSERT_EQ(windy.puffs().size(), 1U);
    EXPECT_GT(windy.puffs().front().m_at.x, calm.puffs().front().m_at.x + 0.1f);
}

TEST(SprayTest, KeepsTheLatest) {
    Spray spray;
    spray.toss({}, UPWARDS, SIZE, static_cast<float>(Spray::MOST));
    spray.toss({50.0f, 0.0f, 0.0f}, UPWARDS, SIZE, 10.0f);
    EXPECT_EQ(spray.puffs().size(), Spray::MOST);
    EXPECT_EQ(std::ranges::count_if(spray.puffs(), [](const Puff& puff) { return puff.m_at.x > 25.0f; }), 10);
}

TEST(SprayTest, CanBeCleared) {
    Spray spray;
    spray.toss({}, UPWARDS, SIZE, 5.9f);
    spray.clear();
    EXPECT_TRUE(spray.puffs().empty());
    spray.toss({}, UPWARDS, SIZE, 0.5f);
    EXPECT_TRUE(spray.puffs().empty());
}

}  // namespace
}  // namespace MakersDozen::Water
