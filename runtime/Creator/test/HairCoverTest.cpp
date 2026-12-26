#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

#include "MakersDozen/Creator/HairCover.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr Vec3 MIDDLE{0.0f, 1.6f, 0.0f};
constexpr float SKULL = 0.1f;
constexpr float REACH = 0.13f;

/// Straight hair from the skull out to `REACH`, over the upper half of a head.
[[nodiscard]] Strands bristles() {
    Strands strands;
    constexpr int COUNT = 20000;
    for (int at = 0; at < COUNT; ++at) {
        const float y = (static_cast<float>(at) + 0.5f) / static_cast<float>(COUNT);
        const float around = static_cast<float>(at) * std::numbers::pi_v<float> * (3.0f - std::sqrt(5.0f));
        const float wide = std::sqrt(1.0f - y * y);
        const Vec3 way{wide * std::cos(around), y, wide * std::sin(around)};
        for (int step = 0; step <= 8; ++step) {
            strands.m_points.push_back(MIDDLE + way * (SKULL + (REACH - SKULL) * static_cast<float>(step) / 8.0f));
        }
        strands.m_starts.push_back(static_cast<std::uint32_t>(strands.m_points.size()));
        strands.m_roots.push_back(static_cast<std::uint32_t>(at));
    }
    return strands;
}

TEST(HairCoverTest, TellsHowFarTheHairReaches) {
    const HairCover cover(bristles(), MIDDLE);
    const Vec3 way = normalize(Vec3{0.4f, 0.7f, 0.5f});

    EXPECT_NEAR(cover.over(MIDDLE + way * SKULL, MIDDLE), REACH - SKULL, 0.003f);
    EXPECT_LT(cover.over(MIDDLE + way * (REACH + 0.02f), MIDDLE), 0.0f);
}

TEST(HairCoverTest, ReachesNowhereWithoutHair) {
    const HairCover cover(bristles(), MIDDLE);

    EXPECT_LT(cover.over(MIDDLE - Vec3{0.0f, SKULL, 0.0f}, MIDDLE), 0.0f);
}

TEST(HairCoverTest, FacesOutOfTheHair) {
    const HairCover cover(bristles(), MIDDLE);
    const Vec3 way = normalize(Vec3{0.4f, 0.7f, 0.5f});

    const Vec3 outward = cover.outward(MIDDLE + way * SKULL, normalize(way + Vec3{0.3f, 0.0f, 0.0f}), MIDDLE, 0.02f);

    EXPECT_GT(dot(outward, way), 0.99f);
}

}  // namespace
}  // namespace MakersDozen::Creator
