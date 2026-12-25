#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/ClipLimits.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::Vec3d;
using Test::aboutX;
using Test::aboutY;
using Test::aboutZ;
using Test::expectNear;

constexpr double DEGREE = std::numbers::pi / 180.0;

class ClipLimitsTest : public Test::ClipFixture {
protected:
    void SetUp() override {
        ClipFixture::SetUp();
        auto limits = canonicalLimits(*m_model);
        ASSERT_TRUE(limits) << limits.error().m_message;
        m_limits = std::move(limits).value();
    }

    /// `clip` with `bone` turned about the world's axes, from its rest pose, by `turn` at `frame`.
    void turnBone(MotionClip& clip, std::size_t frame, std::string_view name, const Mat3d& turn) const {
        const Mat3d& parentRest = m_rest[static_cast<std::size_t>(m_canonical.m_parents[bone(name)])].rotation;
        rotation(clip, frame, name) = Common::transpose(parentRest) * turn * m_rest[bone(name)].rotation;
    }

    /// The angle at the knee of `side` at `frame`: 0 for a straight leg, positive when the heel goes back.
    [[nodiscard]] double kneeBend(const MotionClip& clip, std::size_t frame, const std::string& side) const {
        const auto world = clipWorldPose(clip, frame);
        const Vec3d hip = world[bone("upperleg01" + side)].translation;
        const Vec3d knee = world[bone("lowerleg01" + side)].translation;
        const Vec3d ankle = world[bone("foot" + side)].translation;
        const Vec3d thigh = knee - hip;
        const Vec3d shin = ankle - knee;
        return std::atan2(thigh.z, -thigh.y) - std::atan2(shin.z, -shin.y);
    }

    ClipLimits m_limits;
};

TEST_F(ClipLimitsTest, EveryBoneButTheRootAndTheToesHasALimit) {
    ASSERT_EQ(m_limits.size(), m_canonical.m_names.size());
    for (std::size_t index = 0; index < m_limits.size(); ++index) {
        const std::string& name = m_canonical.m_names[index];
        EXPECT_EQ(m_limits[index].has_value(), index != 0 && !name.starts_with("toe")) << name;
    }
}

TEST_F(ClipLimitsTest, AKneeThatBendsForwardsIsStraightened) {
    MotionClip clip = restClip(3);
    for (const std::string side : {".L", ".R"}) {
        turnBone(clip, 1, "lowerleg01" + side, aboutX(-0.8));
    }
    const auto corrections = limitJoints(clip, m_limits);
    ASSERT_EQ(corrections.size(), 2u);
    for (const JointCorrection& correction : corrections) {
        EXPECT_TRUE(correction.m_bone.starts_with("lowerleg01")) << correction.m_bone;
        EXPECT_EQ(correction.m_frames, 1u);
        EXPECT_EQ(correction.m_worstFrame, 1u);
        EXPECT_EQ(correction.m_kept, 0u);
        EXPECT_NEAR(correction.m_angle, 0.8 - kneeBend(clip, 0, ".L"), 0.03) << "the knee was that much past straight";
    }
    EXPECT_NEAR(kneeBend(clip, 1, ".L"), 0.0, 0.01);
    EXPECT_NEAR(kneeBend(clip, 1, ".R"), 0.0, 0.01);
}

TEST_F(ClipLimitsTest, PosesWithinTheRangesStayAsTheyAre) {
    MotionClip clip = restClip(2);
    turnBone(clip, 1, "lowerleg01.L", aboutX(60.0 * DEGREE));
    turnBone(clip, 1, "upperleg01.L", aboutX(-60.0 * DEGREE));
    turnBone(clip, 1, "head", aboutY(20.0 * DEGREE));
    const MotionClip before = clip;
    EXPECT_TRUE(limitJoints(clip, m_limits).empty());
    for (std::size_t index = 0; index < clip.m_rotations.size(); ++index) {
        expectNear(clip.m_rotations[index], before.m_rotations[index], 0.0);
    }
}

TEST_F(ClipLimitsTest, TheSpineSharesABendOneJointCannotDo) {
    MotionClip clip = restClip(1);
    turnBone(clip, 0, "spine05", aboutX(60.0 * DEGREE));
    const std::size_t chest = bone("spine01");
    const Mat3d asked = clipWorldPose(clip, 0)[chest].rotation;
    const auto corrections = limitJoints(clip, m_limits);
    EXPECT_GE(corrections.size(), 3u) << "20 degrees a joint";
    expectNear(clipWorldPose(clip, 0)[chest].rotation, asked);
    EXPECT_TRUE(limitJoints(clip, m_limits).empty());
}

TEST_F(ClipLimitsTest, ABendTooFarForTheUpperSpineGoesDownIt) {
    MotionClip clip = restClip(1);
    turnBone(clip, 0, "spine01", aboutX(60.0 * DEGREE));
    const std::size_t chest = bone("spine01");
    const Mat3d asked = clipWorldPose(clip, 0)[chest].rotation;
    limitJoints(clip, m_limits);
    expectNear(clipWorldPose(clip, 0)[chest].rotation, asked);
    EXPECT_TRUE(limitJoints(clip, m_limits).empty());
}

TEST_F(ClipLimitsTest, TheForearmTakesTheTwistTheWristCannotDo) {
    MotionClip clip = restClip(1);
    const Vec3d forearm =
        Common::normalize(m_rest[bone("wrist.L")].translation - m_rest[bone("lowerarm01.L")].translation);
    turnBone(clip, 0, "wrist.L", axisAngle(forearm, 150.0 * DEGREE));
    const auto before = clipWorldPose(clip, 0);
    limitJoints(clip, m_limits);
    const auto after = clipWorldPose(clip, 0);
    const std::size_t hand = bone("wrist.L");
    EXPECT_LT(rotationAngle(Common::transpose(before[hand].rotation) * after[hand].rotation), 2.0 * DEGREE);
    expectNear(after[hand].translation, before[hand].translation, 1e-3);
    const std::size_t elbow = bone("lowerarm01.L");
    EXPECT_NEAR(
        rotationAngle(Common::transpose(before[elbow].rotation) * after[elbow].rotation), 25.0 * DEGREE, 2.0 * DEGREE)
        << "what 40 degrees of the wrist and 85 of the lower forearm leave";
}

TEST_F(ClipLimitsTest, TheArmPointsWhereItDidWhenTheCollarboneIsPutBack) {
    MotionClip clip = restClip(1);
    turnBone(clip, 0, "clavicle.R", aboutZ(-70.0 * DEGREE));
    const std::size_t arm = bone("upperarm01.R");
    const Mat3d asked = clipWorldPose(clip, 0)[arm].rotation;
    const auto corrections = limitJoints(clip, m_limits);
    ASSERT_EQ(corrections.size(), 2u);
    EXPECT_EQ(corrections[0].m_bone, "clavicle.R");
    EXPECT_GT(corrections[0].m_angle, 30.0 * DEGREE);
    expectNear(clipWorldPose(clip, 0)[arm].rotation, asked);
}

TEST_F(ClipLimitsTest, AFixedPoseIsReportedAndLeftAlone) {
    MotionClip clip = restClip(2);
    turnBone(clip, 0, "head", aboutY(150.0 * DEGREE));
    turnBone(clip, 1, "head", aboutY(150.0 * DEGREE));
    const Mat3d asked = rotation(clip, 1, "head");
    const auto corrections = limitJoints(clip, m_limits, {false, true});
    ASSERT_EQ(corrections.size(), 3u) << "the neck and the head";
    EXPECT_EQ(corrections[2].m_bone, "head");
    EXPECT_EQ(corrections[2].m_frames, 1u);
    EXPECT_EQ(corrections[2].m_kept, 1u);
    EXPECT_EQ(corrections[0].m_kept, 0u) << "the neck itself is not turned too far";
    expectNear(rotation(clip, 1, "head"), asked, 0.0);
    const Mat3d turned =
        clipWorldPose(clip, 0)[bone("head")].rotation * Common::transpose(m_rest[bone("head")].rotation);
    EXPECT_NEAR(rotationAngle(turned), 4.0 * 24.0 * DEGREE, 1.0 * DEGREE) << "three neck bones and the head";
}

TEST_F(ClipLimitsTest, ACorrectedClipNeedsNoMoreCorrection) {
    MotionClip clip = restClip(1);
    for (const std::string side : {".L", ".R"}) {
        for (const std::string name : {"upperarm01", "lowerarm01", "wrist", "upperleg01", "lowerleg01", "foot"}) {
            turnBone(clip, 0, name + side, aboutX(1.1) * aboutY(2.0) * aboutZ(-0.9));
        }
    }
    EXPECT_GE(limitJoints(clip, m_limits).size(), 8u);
    EXPECT_TRUE(limitJoints(clip, m_limits).empty());
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
