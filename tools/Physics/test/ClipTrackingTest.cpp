#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyEvaluator.h"
#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Character/RigReduction.h"
#include "MakersDozen/Tools/Motion/ClipFitting.h"
#include "MakersDozen/Tools/Motion/KeyedClip.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"
#include "MakersDozen/Tools/Physics/ClipTracking.h"

namespace MakersDozen::Tools::Physics {
namespace {

using Common::Mat3d;
using Common::Vec3d;

constexpr double GRAVITY = 9.81;

class ClipTrackingTest : public ::testing::Test {
protected:
    void SetUp() override {
        auto model = Character::AnnyModel::create(MD_TEST_ANNY_MODEL);
        ASSERT_TRUE(model) << model.error().m_message;
        auto canonical = Motion::canonicalSkeleton(*model.value());
        ASSERT_TRUE(canonical) << canonical.error().m_message;
        m_canonical = std::move(canonical).value();
        auto reduction = Character::reduceRig(
            model.value()->boneLabels(), model.value()->boneParents(), Character::RigProfile::STANDARD);
        ASSERT_TRUE(reduction);
        const Character::RestBody body =
            Character::toGltfFrame(Character::evaluateRestBody(*model.value(), Character::Phenotype{}));
        m_skeleton = Character::buildSkeleton(*model.value(), body, reduction.value());
        auto ragdoll = fitRagdoll(
            m_skeleton,
            Character::buildBodyMesh(*model.value(), body, reduction.value()),
            Character::RagdollProfile::FULL,
            Character::JointLimitStyle::DEFAULT);
        ASSERT_TRUE(ragdoll) << ragdoll.error().m_message;
        m_ragdoll = std::move(ragdoll).value();
    }

    /// The clip `keys` (the `keys` array of a keyed clip) describes on the canonical skeleton.
    [[nodiscard]] Motion::MotionClip keyed(const std::string& keys) const {
        const auto parsed = Motion::parseKeyedClipJson(
            R"({"formatVersion": 1, "name": "probe", "provenance": {"source": "MakersDozen", "take": "test",
                "licence": "MIT"}, "keys": )" +
            keys + "}");
        EXPECT_TRUE(parsed) << parsed.error().m_message;
        const auto clip = Motion::sampleKeyedClip(parsed.value(), m_canonical);
        EXPECT_TRUE(clip) << clip.error().m_message;
        return clip.value();
    }

    /// The body standing with its arms at its sides.
    [[nodiscard]] Motion::MotionClip standing(double seconds) const {
        const std::string pose = R"("bones": {"upperarm01.L": [["z", -40]], "upperarm01.R": [["z", 40]]})";
        return keyed(R"([{"time": 0, )" + pose + R"(}, {"time": )" + std::to_string(seconds) + ", " + pose + "}]");
    }

    [[nodiscard]] TrackingReport check(const Motion::MotionClip& clip) const {
        const auto fitted = Motion::fitClip(clip, m_skeleton);
        EXPECT_TRUE(fitted) << fitted.error().m_message;
        const auto report = checkTracking(fitted.value(), m_skeleton, m_ragdoll);
        EXPECT_TRUE(report) << report.error().m_message;
        return report.value();
    }

    /// `clip` with what each left bone does, measured from its rest pose in the world, done by the right one and the
    /// other way round.
    [[nodiscard]] Motion::MotionClip swapped(const Motion::MotionClip& clip) const {
        const std::vector<Common::RigidTransform> rest = Motion::clipRestWorldPose(m_canonical);
        Motion::MotionClip result = clip;
        const std::size_t bones = rest.size();
        for (std::size_t frame = 0; frame < Motion::frameCount(clip); ++frame) {
            const std::vector<Common::RigidTransform> world = Motion::clipWorldPose(clip, frame);
            std::vector<Mat3d> turned;
            for (std::size_t bone = 0; bone < bones; ++bone) {
                std::string name = m_canonical.m_names[bone];
                if (name.ends_with(".L") || name.ends_with(".R")) {
                    name.back() = name.back() == 'L' ? 'R' : 'L';
                }
                const std::size_t other = Motion::findBone(m_canonical, name).value();
                turned.push_back(world[other].rotation * Common::transpose(rest[other].rotation) * rest[bone].rotation);
                if (bone > 0) {
                    const auto parent = static_cast<std::size_t>(m_canonical.m_parents[bone]);
                    result.m_rotations[frame * bones + bone] = Common::transpose(turned[parent]) * turned[bone];
                }
            }
        }
        return result;
    }

    [[nodiscard]] static bool mentions(const TrackingReport& report, std::string_view part, std::string_view reason) {
        return std::ranges::any_of(report.m_flags, [&](const std::string& flag) {
            return flag.find(part) != std::string::npos && flag.find(reason) != std::string::npos;
        });
    }

    [[nodiscard]] static std::string flags(const TrackingReport& report) {
        std::string text;
        for (const std::string& flag : report.m_flags) {
            text += flag + "\n";
        }
        return text;
    }

    Motion::ClipSkeleton m_canonical;
    Character::Skeleton m_skeleton;
    Ragdoll m_ragdoll;
};

TEST_F(ClipTrackingTest, ASlowWalkPasses) {
    const Motion::MotionClip walk = keyed(R"([
        {"time": 0, "root": [0, -0.02, 0], "bones": {
            "upperleg01.L": [["x", -20]], "lowerleg01.L": [["x", 5]], "foot.L": [["x", 5]],
            "upperleg01.R": [["x", 12]], "lowerleg01.R": [["x", 12]], "foot.R": [["x", -10]],
            "upperarm01.L": [["z", -40], ["x", 12]], "upperarm01.R": [["z", 40], ["x", -12]]}},
        {"time": 0.7, "root": [0, 0, 0.25], "bones": {
            "upperleg01.R": [["x", -20]], "lowerleg01.R": [["x", 45]], "foot.R": [["x", -10]],
            "upperarm01.L": [["z", -40]], "upperarm01.R": [["z", 40]]}},
        {"time": 1.4, "root": [0, -0.02, 0.5], "bones": {
            "upperleg01.R": [["x", -20]], "lowerleg01.R": [["x", 5]], "foot.R": [["x", 5]],
            "upperleg01.L": [["x", 12]], "lowerleg01.L": [["x", 12]], "foot.L": [["x", -10]],
            "upperarm01.L": [["z", -40], ["x", -12]], "upperarm01.R": [["z", 40], ["x", 12]]}}
    ])");
    const TrackingReport report = check(walk);
    EXPECT_TRUE(report.m_flags.empty()) << flags(report);
    ASSERT_EQ(report.m_parts.size(), m_ragdoll.m_bodies.size());
    EXPECT_EQ(report.m_parts[0].m_name, "pelvis");
    for (const PartTracking& part : report.m_parts) {
        EXPECT_LT(part.m_angle, 0.35) << part.m_name;
    }
    EXPECT_EQ(report.m_flightSeconds, 0.0);
}

TEST_F(ClipTrackingTest, ASpinTooFastForTheArmsIsFlagged) {
    Motion::MotionClip spin = standing(1.0);
    const std::size_t bones = m_canonical.m_names.size();
    for (std::size_t frame = 0; frame < Motion::frameCount(spin); ++frame) {
        const double turn = 30.0 * static_cast<double>(frame) * spin.m_frameSeconds;
        spin.m_rotations[frame * bones] = Motion::axisAngle({0.0, 1.0, 0.0}, turn) * spin.m_rotations[frame * bones];
        spin.m_contacts[frame] = {false, false, false, false};
    }
    const TrackingReport report = check(spin);
    EXPECT_TRUE(mentions(report, "upperArm.L", "away from its pose")) << flags(report);
    EXPECT_TRUE(mentions(report, "upperArm.L", "all the strength of its joint")) << flags(report);
    EXPECT_FALSE(mentions(report, "the body", "off the ground")) << flags(report);
}

TEST_F(ClipTrackingTest, HangingInTheAirIsFlaggedAndAThrownBodyIsNot) {
    constexpr double FLIGHT = 0.6;
    Motion::MotionClip jump = standing(1.6);
    Motion::MotionClip hang = jump;
    for (std::size_t frame = 0; frame < Motion::frameCount(jump); ++frame) {
        const double time = static_cast<double>(frame) * jump.m_frameSeconds - 0.5;
        if (time > 0.0 && time < FLIGHT) {
            const double rise = 0.5 * GRAVITY * time * (FLIGHT - time);
            jump.m_rootPositions[frame].y += rise;
            hang.m_rootPositions[frame].y += std::min(rise, 0.1);
            jump.m_contacts[frame] = {false, false, false, false};
            hang.m_contacts[frame] = {false, false, false, false};
        }
    }
    const TrackingReport thrown = check(jump);
    EXPECT_FALSE(mentions(thrown, "the body", "off the ground")) << flags(thrown);
    EXPECT_NEAR(thrown.m_flightSeconds, FLIGHT, 0.08);
    EXPECT_NEAR(thrown.m_thrownSeconds, FLIGHT, 0.08);
    const TrackingReport hung = check(hang);
    EXPECT_TRUE(mentions(hung, "the body", "off the ground")) << flags(hung);
    EXPECT_NEAR(hung.m_thrownSeconds, 2.0 * std::sqrt(2.0 * 0.1 / GRAVITY), 0.08);
}

TEST_F(ClipTrackingTest, LegsWithTheirSidesSwappedAreFlaggedWithWhatTheyHit) {
    const std::string wide = R"("bones": {"upperleg01.L": [["z", 22]], "foot.L": [["z", -22]],
        "upperleg01.R": [["z", -22]], "foot.R": [["z", 22]],
        "upperarm01.L": [["z", -30]], "upperarm01.R": [["z", 30]]})";
    const std::string down = R"("root": [0, -0.06, 0], )";
    const Motion::MotionClip stance =
        keyed(R"([{"time": 0, )" + down + wide + R"(}, {"time": 1, )" + down + wide + "}]");
    const TrackingReport right = check(stance);
    EXPECT_TRUE(right.m_flags.empty()) << flags(right);
    const TrackingReport wrong = check(swapped(stance));
    EXPECT_TRUE(mentions(wrong, "thigh.R", "against lowerSpine and thigh.L")) << flags(wrong);
    EXPECT_TRUE(std::ranges::any_of(wrong.m_touches, [](const PartTouch& touch) {
        return touch.m_first.ends_with(".L") && touch.m_second.ends_with(".R") && touch.m_seconds > 0.5;
    }));
}

TEST_F(ClipTrackingTest, AFootThatStandsBackwardsIsFlagged) {
    const std::string pose = R"("bones": {"upperleg01.R": [["y", 130]], "upperarm01.L": [["z", -40]],
        "upperarm01.R": [["z", 40]]})";
    const TrackingReport report = check(keyed(R"([{"time": 0, )" + pose + R"(}, {"time": 0.5, )" + pose + "}]"));
    EXPECT_TRUE(mentions(report, "foot.R", "from the pelvis")) << flags(report);
    EXPECT_FALSE(mentions(report, "foot.L", "from the pelvis")) << flags(report);
    EXPECT_NEAR(report.m_footTurn, 130.0 * std::numbers::pi / 180.0, 0.02);
}

TEST_F(ClipTrackingTest, StandingStillWithItsWeightOutsideItsFeetIsFlagged) {
    Motion::MotionClip lean = standing(1.0);
    const std::size_t bones = m_canonical.m_names.size();
    const double ankle =
        Motion::clipRestWorldPose(m_canonical)[Motion::findBone(m_canonical, "foot.L").value()].translation.y;
    for (std::size_t frame = 0; frame < Motion::frameCount(lean); ++frame) {
        const Mat3d turn = Motion::axisAngle({1.0, 0.0, 0.0}, 0.45);
        const Vec3d pivot{0.0, ankle, 0.0};
        lean.m_rotations[frame * bones] = turn * lean.m_rotations[frame * bones];
        lean.m_rootPositions[frame] = pivot + turn * (lean.m_rootPositions[frame] - pivot);
    }
    const TrackingReport leaning = check(lean);
    EXPECT_TRUE(mentions(leaning, "stands still", "outside its feet")) << flags(leaning);
    EXPECT_EQ(check(standing(1.0)).m_balance, 0.0);
}

TEST_F(ClipTrackingTest, APartUnderTheFloorIsFlaggedAndABentToeIsNot) {
    Motion::MotionClip kneeling = standing(0.5);
    for (Vec3d& root : kneeling.m_rootPositions) {
        root.y -= 0.3;
    }
    const TrackingReport report = check(kneeling);
    EXPECT_TRUE(mentions(report, "shin.L", "under the floor")) << flags(report);
    EXPECT_TRUE(mentions(report, "shin.R", "under the floor")) << flags(report);
    EXPECT_FALSE(mentions(report, "foot.", "under the floor")) << flags(report);
    EXPECT_FALSE(mentions(report, "thigh.", "under the floor")) << flags(report);
}

TEST_F(ClipTrackingTest, PartsThatTouchInTheRestPoseAreNotReported) {
    Ragdoll heavy = m_ragdoll;
    for (RagdollBody& body : heavy.m_bodies) {
        if (body.m_name.starts_with("thigh.")) {
            body.m_radius *= 1.6;
        }
    }
    const auto fitted = Motion::fitClip(standing(0.5), m_skeleton);
    ASSERT_TRUE(fitted);
    const auto report = checkTracking(fitted.value(), m_skeleton, heavy);
    ASSERT_TRUE(report);
    EXPECT_FALSE(std::ranges::any_of(report.value().m_touches, [](const PartTouch& touch) {
        return touch.m_first == "thigh.L" && touch.m_second == "thigh.R";
    }));
}

TEST_F(ClipTrackingTest, AForearmMayTwistWhereItsBodyOnlyBends) {
    const std::string twisted = R"("bones": {"upperarm01.L": [["z", -40]], "upperarm01.R": [["z", 40]],
        "lowerarm01.L": [["y", 50]]})";
    const TrackingReport report = check(keyed(R"([{"time": 0, )" + twisted + R"(}, {"time": 0.5, )" + twisted + "}]"));
    const auto forearm = std::ranges::find(report.m_parts, "forearm.L", &PartTracking::m_name);
    ASSERT_NE(forearm, report.m_parts.end());
    EXPECT_LT(forearm->m_angle, 0.4);
}

TEST_F(ClipTrackingTest, ALoadIsReportedWithTheTimeAMotorSpendsAtItsLimit) {
    Ragdoll weak = m_ragdoll;
    for (RagdollBody& body : weak.m_bodies) {
        if (body.m_name == "upperArm.L") {
            body.m_joint->m_motorTorque = 0.5;
        }
    }
    const std::string raised = R"("bones": {"upperarm01.L": [["z", 40]]})";
    const auto fitted =
        Motion::fitClip(keyed(R"([{"time": 0, )" + raised + R"(}, {"time": 1, )" + raised + "}]"), m_skeleton);
    ASSERT_TRUE(fitted);
    const auto report = checkTracking(fitted.value(), m_skeleton, weak);
    ASSERT_TRUE(report);
    for (const PartTracking& part : report.value().m_parts) {
        if (part.m_name == "upperArm.L") {
            EXPECT_GT(part.m_motorSeconds, 0.7);
        } else {
            EXPECT_LT(part.m_motorSeconds, 0.2) << part.m_name;
        }
    }
}

TEST_F(ClipTrackingTest, RefusesAClipOfAnotherSkeleton) {
    auto fitted = Motion::fitClip(standing(0.5), m_skeleton);
    ASSERT_TRUE(fitted);
    Motion::FittedClip other = fitted.value();
    other.m_boneCount -= 1;
    const auto report = checkTracking(other, m_skeleton, m_ragdoll);
    ASSERT_FALSE(report);
    EXPECT_EQ(report.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

}  // namespace
}  // namespace MakersDozen::Tools::Physics
