#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "ArrayFileBuilder.h"
#include "CreatorTestData.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/AttachPoints.h"
#include "MakersDozen/Creator/HandGrasps.h"
#include "MakersDozen/Creator/LimbGuard.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

/// How far the middle of a rod that lies across the palm is from it.
constexpr float ROD_HEIGHT = 0.004f;

class HandGraspsTest : public ::testing::TestWithParam<Hand> {
protected:
    void SetUp() override {
        ASSERT_NE(m_grasps, nullptr);
        ASSERT_NE(m_points, nullptr);
        ASSERT_NE(m_guard, nullptr);
        m_points->fit(m_body, {});
        m_guard->measure(m_body, {});
    }

    [[nodiscard]] static AttachPoint palmOf(Hand hand) {
        return hand == Hand::LEFT ? AttachPoint::LEFT_PALM : AttachPoint::RIGHT_PALM;
    }

    /// The grip of `hand` around a rod that is `radius` thick and lies on the palm, across the fingers.
    [[nodiscard]] static Grip aroundRod(Hand hand, float radius) {
        const GridBox box{.m_least = {-0.12f, -0.12f, -0.12f}, .m_spacing = 0.004f, .m_size = {61, 61, 61}};
        std::vector<float> distances(box.count());
        for (int z = 0; z < box.m_size[2]; ++z) {
            for (int y = 0; y < box.m_size[1]; ++y) {
                for (int x = 0; x < box.m_size[0]; ++x) {
                    const Vec3 at =
                        box.m_least +
                        Vec3{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)} * box.m_spacing;
                    distances[box.index(x, y, z)] = std::hypot(at.y, at.z - radius - ROD_HEIGHT) - radius;
                }
            }
        }
        return {.m_hand = hand, .m_grasp = "handle", .m_around = DistanceField(box, std::move(distances))};
    }

    /// Where the last joint and the tip of `finger` are, relative to the palm.
    [[nodiscard]] Vec3 tipOf(Hand hand, const FingerTurns& turns, std::size_t finger) const {
        const auto& joints = m_grasps->joints(hand);
        const Vec3 wrist = m_body.m_joints[m_points->joint(palmOf(hand))];
        const Vec3 end = m_guard->fingerEnds()[finger].m_tip;
        const Vec3 tip{hand == Hand::LEFT ? end.x : -end.x, end.y, end.z};
        Quat turn{};
        Vec3 place = m_body.m_joints[joints[finger * FINGER_JOINTS]] - wrist;
        for (std::size_t joint = 0; joint < FINGER_JOINTS; ++joint) {
            const std::size_t at = finger * FINGER_JOINTS + joint;
            turn = turn * turns[at];
            const Vec3 bone =
                joint + 1 < FINGER_JOINTS ? m_body.m_joints[joints[at + 1]] - m_body.m_joints[joints[at]] : tip;
            place = place + rotate(turn, bone);
        }
        const Transform& palm = m_points->onJoint(palmOf(hand));
        return rotate(conjugate(palm.rotation), place - palm.translation);
    }

    [[nodiscard]] FingerTurns around(const Grip& grip) const {
        return m_grasps->around(grip, m_points->onJoint(palmOf(grip.m_hand)), m_body.m_joints, m_guard->fingerEnds());
    }

    const BodyShape m_body = Testing::bodySpace().shape({});
    const std::unique_ptr<ArrayFile> m_file = ArrayFile::create(Testing::readData("holds.mdca"));
    const std::unique_ptr<HandGrasps> m_grasps = HandGrasps::create(*m_file, Testing::bodySpace());
    const std::unique_ptr<AttachPoints> m_points = AttachPoints::create(*m_file, Testing::bodySpace());
    const std::unique_ptr<LimbGuard> m_guard = LimbGuard::create(Testing::bodySpace());
};

TEST_P(HandGraspsTest, KnowsTheWaysToHoldThings) {
    for (const std::string_view name : {"relaxed", "open", "fist", "handle", "trigger", "flat", "pinch"}) {
        EXPECT_TRUE(m_grasps->find(name).has_value()) << name;
    }
    EXPECT_FALSE(m_grasps->find("claw").has_value());
}

TEST_P(HandGraspsTest, BringsTheFingertipsToThePalmInAFist) {
    const FingerTurns stretched = m_grasps->held(m_grasps->find("open").value(), GetParam(), 1.0f);
    const FingerTurns fist = m_grasps->held(m_grasps->find("fist").value(), GetParam(), 1.0f);
    for (std::size_t finger = 1; finger < LimbGuard::FINGERS; ++finger) {
        const float open = length(tipOf(GetParam(), stretched, finger));
        const float closed = length(tipOf(GetParam(), fist, finger));
        EXPECT_LT(closed, 0.05f) << finger;
        EXPECT_LT(closed, open - 0.02f) << finger;
    }
}

TEST_P(HandGraspsTest, ClosesAroundAThingWithoutGoingIntoIt) {
    for (const float radius : {0.010f, 0.016f}) {
        const FingerTurns turns = around(aroundRod(GetParam(), radius));
        for (std::size_t finger = 1; finger < LimbGuard::FINGERS; ++finger) {
            const Vec3 tip = tipOf(GetParam(), turns, finger);
            const float outside = std::hypot(tip.y, tip.z - radius - ROD_HEIGHT) - radius;
            const float thickness = m_guard->fingerEnds()[finger].m_radius;
            EXPECT_GT(outside, thickness - 0.004f) << "finger " << finger << ", radius " << radius;
            EXPECT_LT(outside, thickness + 0.012f) << "finger " << finger << ", radius " << radius;
        }
    }
}

TEST_P(HandGraspsTest, StaysMoreOpenAroundAThickerThing) {
    const FingerTurns thin = around(aroundRod(GetParam(), 0.008f));
    const FingerTurns thick = around(aroundRod(GetParam(), 0.020f));
    const auto bend = [](const FingerTurns& turns, std::size_t finger) {
        float sum = 0.0f;
        for (std::size_t joint = 0; joint < FINGER_JOINTS; ++joint) {
            sum += 2.0f * std::acos(std::min(std::abs(turns[finger * FINGER_JOINTS + joint].w), 1.0f));
        }
        return sum;
    };
    for (std::size_t finger = 1; finger < LimbGuard::FINGERS; ++finger) {
        EXPECT_GT(bend(thin, finger), bend(thick, finger) + 0.2f) << finger;
    }
}

TEST_P(HandGraspsTest, RejectsAFileWithoutGrasps) {
    const std::unique_ptr<ArrayFile> file = Testing::ArrayFileBuilder().addText("grasps", "fist").build();
    EXPECT_EQ(HandGrasps::create(*file, Testing::bodySpace()), nullptr);
}

INSTANTIATE_TEST_SUITE_P(BothHands, HandGraspsTest, ::testing::Values(Hand::LEFT, Hand::RIGHT));

}  // namespace
}  // namespace MakersDozen::Creator
