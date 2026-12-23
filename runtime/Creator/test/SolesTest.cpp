#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

#include "MakersDozen/Creator/Soles.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr std::array<Vec3, 2> ANKLES{Vec3{0.1f, 0.08f, 0.0f}, Vec3{-0.1f, 0.08f, 0.0f}};

/// Two slabs, 0.02 m thick with their undersides at `floor`, and a leg over each.
std::vector<Vec3> twoFeet(float floor) {
    std::vector<Vec3> points;
    for (const Vec3& ankle : ANKLES) {
        for (int step = 0; step <= 20; ++step) {
            const float along = -0.05f + 0.01f * static_cast<float>(step);
            points.push_back({ankle.x, floor, along});
            points.push_back({ankle.x, floor + 0.02f, along});
        }
        points.push_back({ankle.x, 0.4f, 0.0f});
    }
    return points;
}

TEST(SolesTest, FindsTheUndersideOfEachFoot) {
    const Soles soles = solesOf(twoFeet(-0.01f), ANKLES);

    for (std::size_t side = 0; side < ANKLES.size(); ++side) {
        ASSERT_FALSE(soles.m_points[side].empty());
        for (const Vec3& point : soles.m_points[side]) {
            EXPECT_FLOAT_EQ(point.x, ANKLES[side].x);
            EXPECT_FLOAT_EQ(point.y, -0.01f);
        }
    }
}

TEST(SolesTest, ReachesFromTheHeelToTheToes) {
    const Soles soles = solesOf(twoFeet(0.0f), ANKLES);

    const auto [back, front] = std::ranges::minmax(soles.m_points[0], {}, &Vec3::z);
    EXPECT_NEAR(back.z, -0.05f, 0.02f);
    EXPECT_NEAR(front.z, 0.15f, 0.02f);
}

TEST(SolesTest, HasItsGroundUnderTheLowestPlace) {
    EXPECT_FLOAT_EQ(solesOf(twoFeet(-0.015f), ANKLES).ground(), -0.015f);
}

TEST(SolesTest, HasItsGroundAtZeroWithoutFeet) {
    EXPECT_FLOAT_EQ(solesOf({}, ANKLES).ground(), 0.0f);
}

}  // namespace
}  // namespace MakersDozen::Creator
