#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/TakeRepair.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::Vec3d;
using Test::aboutX;
using Test::expectNear;
using Contacts = std::array<bool, FOOT_POINT_COUNT>;

constexpr Contacts BOTH_FEET{true, true, true, true};
constexpr Contacts NO_FOOT{};

class TakeRepairTest : public Test::ClipFixture {
protected:
    void SetUp() override {
        ClipFixture::SetUp();
        auto limits = canonicalLimits(*m_model);
        ASSERT_TRUE(limits) << limits.error().m_message;
        m_limits = std::move(limits).value();
    }

    /// The body at rest, its feet marked as touching the ground.
    [[nodiscard]] MotionClip standing(std::size_t frames) const {
        MotionClip clip = restClip(frames);
        clip.m_contacts.assign(frames, BOTH_FEET);
        return clip;
    }

    /// Bends the left knee the wrong way by `angle` at `frame`.
    void breakKnee(MotionClip& clip, std::size_t frame, double angle) const {
        const std::size_t knee = bone("lowerleg01.L");
        const Mat3d& above = m_rest[static_cast<std::size_t>(m_canonical.m_parents[knee])].rotation;
        clip.m_rotations[frame * m_canonical.m_names.size() + knee] =
            Common::transpose(above) * aboutX(-angle) * m_rest[knee].rotation;
    }

    ClipLimits m_limits;
};

TEST_F(TakeRepairTest, StandsAFloatingClipOnTheGround) {
    MotionClip clip = standing(20);
    for (Vec3d& root : clip.m_rootPositions) {
        root.y += 0.3;
    }
    const auto repair = repairTake(clip, {}, m_limits);
    ASSERT_TRUE(repair) << repair.error().m_message;
    EXPECT_NEAR(clip.m_rootPositions[7].y, m_canonical.m_rest[0].translation.y, 1e-9);
    EXPECT_EQ(clip.m_contacts[7], BOTH_FEET);
    EXPECT_TRUE(repair.value().m_joints.empty());
}

TEST_F(TakeRepairTest, KeepsTheHeightOfAClipWithAPose) {
    MotionClip clip = standing(20);
    for (Vec3d& root : clip.m_rootPositions) {
        root.y += 0.3;
    }
    ClipTargets targets;
    targets.m_poses.push_back(
        {.m_frame = 0,
         .m_root = clip.m_rootPositions[0],
         .m_rotations = {
             clip.m_rotations.begin(),
             clip.m_rotations.begin() + static_cast<std::ptrdiff_t>(m_canonical.m_names.size())}});
    ASSERT_TRUE(repairTake(clip, targets, m_limits));
    EXPECT_NEAR(clip.m_rootPositions[7].y, m_canonical.m_rest[0].translation.y + 0.3, 1e-9);
    EXPECT_EQ(clip.m_contacts[7], NO_FOOT) << "a foot 30 cm up cannot touch the ground";
}

TEST_F(TakeRepairTest, StraightensAKneeAndSaysSoButKeepsThePoseOfItsAuthor) {
    MotionClip clip = standing(30);
    breakKnee(clip, 4, 0.8);
    breakKnee(clip, 20, 0.8);
    const MotionClip raw = clip;
    const std::size_t bones = m_canonical.m_names.size();
    ClipTargets targets;
    targets.m_poses.push_back(
        {.m_frame = 20,
         .m_root = clip.m_rootPositions[20],
         .m_rotations = {
             clip.m_rotations.begin() + static_cast<std::ptrdiff_t>(20 * bones),
             clip.m_rotations.begin() + static_cast<std::ptrdiff_t>(21 * bones)}});
    const auto repair = repairTake(clip, targets, m_limits);
    ASSERT_TRUE(repair) << repair.error().m_message;
    const std::size_t knee = bone("lowerleg01.L");
    expectNear(clip.m_rotations[20 * bones + knee], raw.m_rotations[20 * bones + knee]);
    EXPECT_GT(
        rotationAngle(Common::transpose(raw.m_rotations[4 * bones + knee]) * clip.m_rotations[4 * bones + knee]), 0.5);
    const auto found =
        std::ranges::find(repair.value().m_joints, std::string("lowerleg01.L"), &JointCorrection::m_bone);
    ASSERT_NE(found, repair.value().m_joints.end());
    EXPECT_GE(found->m_kept, 1u);
    EXPECT_EQ(found->m_worstFrame, 4u);
}

TEST_F(TakeRepairTest, SaysHowFarTheClipWasFromItsTargets) {
    MotionClip clip = standing(40);
    ClipTargets targets;
    targets.m_path.push_back({.m_frame = 0, .m_x = 0.0, .m_z = 0.0});
    targets.m_path.push_back({.m_frame = 39, .m_x = 0.0, .m_z = 0.5});
    const auto repair = repairTake(clip, targets, m_limits);
    ASSERT_TRUE(repair) << repair.error().m_message;
    EXPECT_NEAR(repair.value().m_before.m_place, 0.5, 0.05);
    EXPECT_LT(repair.value().m_after.m_place, 1e-5);
}

TEST_F(TakeRepairTest, DropsContactsOfOneFrameAndOfFeetInTheAir) {
    MotionClip clip = standing(12);
    clip.m_contacts[2] = NO_FOOT;
    clip.m_contacts[4] = NO_FOOT;
    clip.m_rootPositions[8].y += 0.2;
    ASSERT_TRUE(groundContacts(clip));
    const std::vector<Contacts> expected = {
        BOTH_FEET,
        BOTH_FEET,
        NO_FOOT,
        NO_FOOT,
        NO_FOOT,
        BOTH_FEET,
        BOTH_FEET,
        BOTH_FEET,
        NO_FOOT,
        BOTH_FEET,
        BOTH_FEET,
        BOTH_FEET};
    EXPECT_EQ(clip.m_contacts, expected);
}

TEST_F(TakeRepairTest, MeasuresHowFastFeetOnTheGroundSlide) {
    MotionClip clip = standing(11);
    for (std::size_t frame = 0; frame < 11; ++frame) {
        clip.m_rootPositions[frame].x += 0.01 * static_cast<double>(frame);
    }
    EXPECT_NEAR(footSkate(clip), 0.3, 1e-9);
    clip.m_contacts.assign(11, NO_FOOT);
    EXPECT_EQ(footSkate(clip), 0.0);
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
