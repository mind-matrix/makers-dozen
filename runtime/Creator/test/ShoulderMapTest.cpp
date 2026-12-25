#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

#include "CreatorTestData.h"
#include "Junk/Core/Quat.h"
#include "MakersDozen/Creator/ShoulderMap.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;

class ShoulderMapTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_NE(m_map, nullptr);
        m_map->dress(m_body, m_bare, {});
        m_map->pose(m_still);
    }

    [[nodiscard]] Vec3 placeOf(const char* joint) const {
        return m_body.m_joints[Testing::bodySpace().findJoint(joint).value()];
    }

    const BodyShape m_body = Testing::bodySpace().shape({});
    const std::vector<bool> m_bare = std::vector<bool>(m_body.m_surface.m_positions.size(), false);
    const std::vector<Transform> m_still = std::vector<Transform>(Testing::bodySpace().jointCount());
    const std::unique_ptr<ShoulderMap> m_map = ShoulderMap::create(Testing::bodySpace());
};

TEST_F(ShoulderMapTest, ReachesInEveryDirection) {
    EXPECT_EQ(m_map->reaches().size(), ShoulderMap::AROUND * ShoulderMap::RISES);
    for (const float reach : m_map->reaches()) {
        EXPECT_GT(reach, 0.05f);
        EXPECT_LT(reach, 0.60f);
    }
}

TEST_F(ShoulderMapTest, HoldsTheShouldersInsideAndTheEarsOutside) {
    EXPECT_LT(m_map->at(placeOf("upperarm01.L")).m_distance, -0.01f);
    EXPECT_LT(m_map->at(placeOf("upperarm01.R")).m_distance, -0.01f);
    EXPECT_GT(m_map->at(m_body.m_eyes[0].m_centre + Vec3{0.06f, 0.0f, 0.0f}).m_distance, 0.05f);
}

TEST_F(ShoulderMapTest, LeadsOutwards) {
    const Vec3 above = placeOf("upperarm01.L") + Vec3{0.0f, 0.02f, 0.0f};
    const SurfaceDistance near = m_map->at(above);

    EXPECT_GT(near.m_outward.x, 0.0f);
    EXPECT_GT(near.m_outward.y, 0.0f);
    EXPECT_NEAR(m_map->at(above - near.m_outward * near.m_distance).m_distance, 0.0f, 0.003f);
}

TEST_F(ShoulderMapTest, LeadsSquareOffTheSurface) {
    constexpr float STEP = 0.015f;
    float along = 0.0f;
    float alongFromCentre = 0.0f;
    for (float aside = -0.9f; aside < 0.95f; aside += 0.1f) {
        const Vec3 way = normalize(Vec3{aside, 0.5f, -0.6f});
        const Vec3 place = m_map->centre() + way * m_map->reach(way);
        const auto beside = [&](const Vec3& outward) {
            const Vec3 step = normalize(cross(outward, {0.0f, 1.0f, 0.0f})) * STEP;
            return std::abs(m_map->at(place + step).m_distance) + std::abs(m_map->at(place - step).m_distance);
        };
        along += beside(m_map->at(place).m_outward);
        alongFromCentre += beside(way);
    }
    EXPECT_LT(along, alongFromCentre * 0.6f);
}

TEST_F(ShoulderMapTest, IsAlikeOnBothSides) {
    for (std::size_t at = 0; at < m_map->reaches().size(); ++at) {
        const std::size_t row = at / ShoulderMap::AROUND;
        const std::size_t mirrored = (ShoulderMap::AROUND - at % ShoulderMap::AROUND) % ShoulderMap::AROUND;
        EXPECT_NEAR(m_map->reaches()[at], m_map->reaches()[row * ShoulderMap::AROUND + mirrored], 0.02f);
    }
}

TEST_F(ShoulderMapTest, FollowsAnArmThatIsLifted) {
    const std::size_t arm = Testing::bodySpace().findJoint("upperarm01.L").value();
    const std::span<const std::int16_t> parents = Testing::bodySpace().jointParents();
    const Transform lift{.translation = {}, .rotation = Junk::Core::Quat{0.0f, 0.0f, 0.38268343f, 0.92387953f}};
    std::vector<Transform> posed = m_still;
    std::vector<bool> isLifted(posed.size(), false);
    for (std::size_t joint = 0; joint < posed.size(); ++joint) {
        isLifted[joint] = joint == arm || (parents[joint] >= 0 && isLifted[static_cast<std::size_t>(parents[joint])]);
        if (isLifted[joint]) {
            posed[joint] = {
                .translation = m_body.m_joints[arm] - rotate(lift.rotation, m_body.m_joints[arm]),
                .rotation = lift.rotation};
        }
    }
    const Vec3 overTheArm = placeOf("upperarm01.L") + Vec3{0.10f, 0.03f, 0.0f};
    ASSERT_GT(m_map->at(overTheArm).m_distance, 0.0f);

    m_map->pose(posed);

    EXPECT_LT(m_map->at(overTheArm).m_distance, 0.0f);
}

TEST_F(ShoulderMapTest, LeavesHairThatIsFarInside) {
    const Vec3 way = normalize(placeOf("upperarm01.L") - m_map->centre());
    const float reach = m_map->reach(way);

    EXPECT_NEAR(m_map->at(m_map->centre() + way * (reach - 0.05f)).m_distance, -0.05f, 0.005f);
    EXPECT_NEAR(m_map->at(m_map->centre() + way * std::max(reach - 0.17f, 0.001f)).m_distance, 0.0f, 1.0e-4f);
}

TEST_F(ShoulderMapTest, MakesRoomForClothes) {
    WornCloth cloth{.m_influences = Testing::bodySpace().surface().influences()};
    for (const Vec3& place : m_body.m_surface.m_positions) {
        cloth.m_positions.push_back(place + normalize(place - m_map->centre()) * 0.03f);
    }
    const Vec3 front = m_map->centre() + Vec3{0.0f, 0.0f, 0.3f};
    const float bare = m_map->at(front).m_distance;

    m_map->dress(m_body, std::vector<bool>(m_bare.size(), true), std::array{cloth});
    m_map->pose(m_still);

    EXPECT_NEAR(m_map->at(front).m_distance, bare - 0.03f, 0.004f);
}

}  // namespace
}  // namespace MakersDozen::Creator
