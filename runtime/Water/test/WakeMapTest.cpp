#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "MakersDozen/Water/WakeMap.h"

namespace MakersDozen::Water {
namespace {

using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;

/// Moves `map` on for `seconds`.
void run(WakeMap& map, float seconds) {
    for (float passed = 0.0f; passed < seconds; passed += FRAME) {
        (void)map.advance(FRAME);
    }
}

/// How far the water stands off its level `away` metres from the origin, at most.
float swellAt(const WakeMap& map, float away) {
    float most = 0.0f;
    for (int step = 0; step < 16; ++step) {
        const float turn = 0.3927f * static_cast<float>(step);
        most = std::max(most, std::abs(map.at(away * std::sin(turn), away * std::cos(turn)).m_height));
    }
    return most;
}

TEST(WakeMapTest, IsStillUntilItIsPushed) {
    WakeMap map;
    EXPECT_FALSE(map.advance(1.0f));
    map.push({}, 0.6f, 0.1f, 0.0f);
    EXPECT_GT(map.at(0.1f, 0.1f).m_height, 0.03f);
    EXPECT_TRUE(map.advance(0.05f));
}

TEST(WakeMapTest, SendsRipplesOut) {
    WakeMap map;
    map.push({}, 1.0f, 0.3f, 0.0f);
    EXPECT_EQ(swellAt(map, 4.0f), 0.0f);
    run(map, 1.5f);
    EXPECT_GT(swellAt(map, 4.0f), 0.002f);
    EXPECT_LT(swellAt(map, 12.0f), 0.0005f);
}

TEST(WakeMapTest, KeepsFoamAWhile) {
    WakeMap map;
    for (int push = 0; push < 5; ++push) {
        map.push({}, 1.0f, 0.0f, 0.5f);
    }
    EXPECT_GT(map.at(0.1f, 0.1f).m_foam, 0.9f);
    EXPECT_LE(map.at(0.1f, 0.1f).m_foam, 1.0f);
    run(map, 1.0f);
    EXPECT_GT(map.at(0.1f, 0.1f).m_foam, 0.05f);
    run(map, 30.0f);
    EXPECT_EQ(map.at(0.1f, 0.1f).m_foam, 0.0f);
    EXPECT_FALSE(map.advance(1.0f));
}

TEST(WakeMapTest, KeepsWhatIsNearAsItMovesOn) {
    WakeMap map;
    const Vec3 place{10.0f, 0.0f, -6.0f};
    map.push(place, 0.8f, 0.2f, 0.5f);
    const WakeMap::Cell before = map.at(place.x, place.z);
    map.follow({30.0f, 0.0f, 20.0f});
    EXPECT_EQ(map.at(place.x, place.z).m_height, before.m_height);
    EXPECT_EQ(map.at(place.x, place.z).m_foam, before.m_foam);
    EXPECT_EQ(map.middle().x, 30.0f);
}

TEST(WakeMapTest, ForgetsWhatIsFarBehind) {
    WakeMap map;
    map.push({}, 0.8f, 0.2f, 0.5f);
    for (float along = 0.0f; along <= WakeMap::WIDTH; along += 1.0f) {
        map.follow({0.0f, 0.0f, along});
    }
    EXPECT_EQ(map.at(0.0f, 0.0f).m_height, 0.0f);
    EXPECT_EQ(map.at(0.0f, WakeMap::WIDTH).m_height, 0.0f);
    map.follow({});
    EXPECT_EQ(map.at(0.0f, 0.0f).m_foam, 0.0f);
}

TEST(WakeMapTest, TakesNothingFromOutside) {
    WakeMap map;
    map.push({0.6f * WakeMap::WIDTH, 0.0f, 0.0f}, 0.8f, 0.2f, 0.5f);
    EXPECT_FALSE(map.advance(1.0f));
    EXPECT_EQ(map.at(0.6f * WakeMap::WIDTH, 0.0f).m_height, 0.0f);
}

TEST(WakeMapTest, SaysWhereItsCellsAre) {
    WakeMap map;
    const Vec3 middle{200.0f, 0.0f, -300.0f};
    map.follow(middle);
    map.push(middle, 0.4f, 0.2f, 0.0f);
    const auto wrapped = [](float place) {
        const auto cell = static_cast<long>(std::floor(place / WakeMap::CELL));
        constexpr auto SIDE = static_cast<long>(WakeMap::SIDE);
        return static_cast<std::size_t>((cell % SIDE + SIDE) % SIDE);
    };
    const std::size_t index = wrapped(middle.z) * WakeMap::SIDE + wrapped(middle.x);
    EXPECT_GT(map.cells()[index].m_height, 0.0f);
    EXPECT_EQ(map.cells()[index].m_height, map.at(middle.x, middle.z).m_height);
}

TEST(WakeMapTest, CanBeCalmed) {
    WakeMap map;
    map.push({}, 0.8f, 0.2f, 0.5f);
    map.clear();
    EXPECT_EQ(map.at(0.0f, 0.0f).m_height, 0.0f);
    EXPECT_FALSE(map.advance(1.0f));
}

}  // namespace
}  // namespace MakersDozen::Water
