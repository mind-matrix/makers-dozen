#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Junk/Animation/Pose.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Roaming/RoamingMotion.h"
#include "RoamingFixture.h"

namespace MakersDozen::Roaming {
namespace {

using Junk::Core::Vec3;

TEST(RoamingMotionTest, HasActionsForEveryKind) {
    ASSERT_NE(roamingMotion(), nullptr);
    for (std::uint8_t kind = 0; kind < static_cast<std::uint8_t>(ActionKind::COUNT); ++kind) {
        EXPECT_TRUE(std::ranges::any_of(
            roamingMotion()->actions(),
            [&](const Action& action) { return action.m_kind == static_cast<ActionKind>(kind); }))
            << "kind " << int{kind};
    }
}

TEST(RoamingMotionTest, JumpsLeaveTheGroundAndLandAhead) {
    ASSERT_NE(roamingMotion(), nullptr);
    for (const Action& action : roamingMotion()->actions()) {
        EXPECT_EQ(action.m_way.size(), action.m_last - action.m_first + 1);
        EXPECT_LT(action.m_first, action.m_leaves);
        const bool isRise = action.m_kind == ActionKind::RISE_FROM_FRONT || action.m_kind == ActionKind::RISE_FROM_BACK;
        if (isRise) {
            EXPECT_EQ(action.m_leaves, action.m_lands);
        } else {
            EXPECT_LT(action.m_leaves, action.m_lands);
        }
        EXPECT_LT(action.m_lands, action.m_last);
        if (action.m_kind == ActionKind::LEAP) {
            EXPECT_GT(action.flight(), 0.8f);
            EXPECT_GT(action.at(action.m_lands).m_place.z, action.at(action.m_leaves).m_place.z);
        }
    }
}

TEST(RoamingMotionTest, StandsStillWhereItSaysSo) {
    ASSERT_NE(roamingMotion(), nullptr);
    const Vec3 travel = roamingMotion()->database()->travel({.m_frame = roamingMotion()->standingFrame()});
    EXPECT_LT(std::hypot(travel.x, travel.z), 0.05f);
}

TEST(RoamingMotionTest, ClenchesTheHandsOfWhoeverRuns) {
    ASSERT_NE(roamingMotion(), nullptr);
    const Creator::BodySpace& space = Creator::Testing::bodySpace();
    const std::size_t finger = space.findJoint("finger3-1.L").value();
    const auto turnAt = [&](float speed) {
        Junk::Animation::Pose pose(motionLibrary().rig().m_nodes.m_parents.size());
        roamingMotion()->holdFingers(speed, pose);
        return 2.0f * std::acos(std::min(std::abs(pose[finger].rotation.w), 1.0f));
    };
    EXPECT_GT(turnAt(4.0f), turnAt(1.0f) + 0.2f);
}

}  // namespace
}  // namespace MakersDozen::Roaming
