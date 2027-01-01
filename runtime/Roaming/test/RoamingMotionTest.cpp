#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

#include "Junk/Animation/MotionDatabase.h"
#include "Junk/Animation/Pose.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Roaming/RoamingMotion.h"
#include "RoamingFixture.h"

namespace MakersDozen::Roaming {
namespace {

using Junk::Core::Transform;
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

TEST(RoamingMotionTest, KnowsWhatItsWaysOverObstaclesWereMadeAt) {
    ASSERT_NE(roamingMotion(), nullptr);
    for (const Action& action : roamingMotion()->actions()) {
        if (action.m_kind == ActionKind::VAULT || action.m_kind == ActionKind::STEP_OVER) {
            EXPECT_GT(action.m_height, 0.2f);
            EXPECT_GT(action.m_front, 0.0f);
        }
        if (action.m_kind == ActionKind::CLIMB) {
            EXPECT_GT(action.m_height, 0.3f);
        }
        if (action.m_kind == ActionKind::HOP || action.m_kind == ActionKind::ROLL) {
            EXPECT_FLOAT_EQ(action.m_height, 0.0f);
        }
    }
}

TEST(RoamingMotionTest, StandsStillWhereItSaysSo) {
    ASSERT_NE(roamingMotion(), nullptr);
    const Vec3 travel = roamingMotion()->database()->travel({.m_frame = roamingMotion()->standingFrame()});
    EXPECT_LT(std::hypot(travel.x, travel.z), 0.05f);
}

TEST(RoamingMotionTest, TurnsNoJointFasterThanPeopleDo) {
    ASSERT_NE(roamingMotion(), nullptr);
    constexpr float MOST = 45.0f * std::numbers::pi_v<float> / 180.0f;
    const Junk::Animation::MotionDatabase& database = *roamingMotion()->database();
    std::vector<Transform> pose(database.nodeCount());
    std::vector<Transform> next(database.nodeCount());
    for (const Junk::Animation::MotionStretch& stretch : database.stretches()) {
        float most = 0.0f;
        database.sample({.m_frame = stretch.m_first}, 0.0f, next);
        for (std::uint32_t frame = 1; frame < stretch.m_frames; ++frame) {
            std::swap(pose, next);
            database.sample({.m_frame = stretch.m_first + frame}, 0.0f, next);
            for (std::size_t joint = 1; joint < Creator::Testing::bodySpace().jointCount(); ++joint) {
                const float alike = std::abs(dot(pose[joint].rotation, next[joint].rotation));
                most = std::max(most, 2.0f * std::acos(std::min(alike, 1.0f)));
            }
        }
        EXPECT_LT(most, MOST) << roamingMotion()->nameOf(stretch.m_first);
    }
}

TEST(RoamingMotionTest, WhoeverGoesIsUprightForTheirSpeed) {
    ASSERT_NE(roamingMotion(), nullptr);
    const Creator::BodySpace& space = Creator::Testing::bodySpace();
    const Junk::Animation::MotionDatabase& database = *roamingMotion()->database();
    std::vector<Transform> pose(database.nodeCount());
    std::vector<std::size_t> trunk{space.findJoint("spine01").value()};
    while (space.jointParents()[trunk.back()] >= 0) {
        trunk.push_back(static_cast<std::size_t>(space.jointParents()[trunk.back()]));
    }
    for (const Junk::Animation::MotionStretch& stretch : database.stretches()) {
        if (stretch.m_tags != static_cast<std::uint32_t>(MotionTag::GO)) {
            continue;
        }
        std::vector<float> leans(stretch.m_frames);
        std::vector<float> speeds(stretch.m_frames);
        for (std::uint32_t frame = 0; frame < stretch.m_frames; ++frame) {
            const Junk::Animation::MotionFrame at{.m_frame = stretch.m_first + frame};
            database.sample(at, 0.0f, pose);
            Vec3 up{0.0f, 1.0f, 0.0f};
            for (const std::size_t joint : trunk) {
                up = rotate(pose[joint].rotation, up);
            }
            leans[frame] = std::acos(std::clamp(up.y, -1.0f, 1.0f)) * 180.0f / std::numbers::pi_v<float>;
            const Vec3 travel = database.travel(at);
            speeds[frame] = std::hypot(travel.x, travel.z);
        }
        const auto middle = [](std::vector<float>& values) {
            std::ranges::nth_element(values, values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2));
            return values[values.size() / 2];
        };
        EXPECT_LT(std::ranges::max(leans), 50.0f) << roamingMotion()->nameOf(stretch.m_first);
        EXPECT_LT(middle(leans), 20.0f + 6.0f * middle(speeds)) << roamingMotion()->nameOf(stretch.m_first);
    }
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
