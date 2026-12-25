#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/ClipTargets.h"
#include "MakersDozen/Tools/Motion/MotionFeatures.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::ToolErrorCode;
using Common::Vec3d;
using Test::aboutX;
using Test::aboutY;
using Test::aboutZ;
using Test::expectNear;
using ::testing::HasSubstr;

constexpr std::size_t FRAMES = 90;
/// The frames of a quarter second, over which a change fades out.
constexpr std::size_t FADE = 8;

class ClipTargetsTest : public Test::ClipFixture {
protected:
    /// The body gliding along +Z at 1 m/s, but for the frames 30 to 50 in which it stands still.
    [[nodiscard]] MotionClip glide() const {
        MotionClip clip = restClip(FRAMES);
        for (std::size_t frame = 1; frame < FRAMES; ++frame) {
            const double step = frame > 30 && frame <= 50 ? 0.0 : DATASET_FRAME_SECONDS;
            clip.m_rootPositions[frame] = clip.m_rootPositions[frame - 1] + Vec3d{0.0, 0.0, step};
        }
        return clip;
    }

    /// `clip`'s own pose at `frame`, turned by 0.4, leaning by 0.3 and 0.2 m lower, with an arm raised by 1.
    [[nodiscard]] PoseTarget otherPose(const MotionClip& clip, std::size_t frame) const {
        PoseTarget pose{.m_frame = frame, .m_root = clip.m_rootPositions[frame], .m_rotations = {}};
        const auto own = frameRotations(clip, frame);
        pose.m_rotations.assign(own.begin(), own.end());
        pose.m_rotations[0] = aboutY(0.4) * aboutX(0.3) * pose.m_rotations[0];
        pose.m_rotations[bone("upperarm01.L")] = aboutZ(1.0) * pose.m_rotations[bone("upperarm01.L")];
        pose.m_root.y -= 0.2;
        return pose;
    }

    [[nodiscard]] static bool isSame(const Mat3d& a, const Mat3d& b) {
        return std::ranges::equal(a.m, b.m, [](const auto& x, const auto& y) { return std::ranges::equal(x, y); });
    }

    /// Whether two clips hold exactly the same numbers at `frame`.
    [[nodiscard]] static bool isSameFrame(const MotionClip& a, const MotionClip& b, std::size_t frame) {
        const Vec3d apart = a.m_rootPositions[frame] - b.m_rootPositions[frame];
        return Common::length(apart) == 0.0 &&
               std::ranges::equal(frameRotations(a, frame), frameRotations(b, frame), isSame);
    }

    /// The largest turn of one bone from a frame to the next.
    [[nodiscard]] static double largestStep(const MotionClip& clip) {
        double largest = 0.0;
        const std::size_t bones = clip.m_skeleton.m_names.size();
        for (std::size_t index = bones; index < clip.m_rotations.size(); ++index) {
            largest = std::max(
                largest, rotationAngle(Common::transpose(clip.m_rotations[index - bones]) * clip.m_rotations[index]));
        }
        return largest;
    }

    [[nodiscard]] Vec3d placeOf(const MotionClip& clip, std::size_t frame, std::string_view name) const {
        return clipWorldPose(clip, frame)[bone(name)].translation;
    }
};

TEST_F(ClipTargetsTest, TakesTheContactsOfAPoseOver) {
    MotionClip clip = restClip(5);
    clip.m_contacts.assign(5, {true, true, false, false});
    ClipTargets targets;
    targets.m_poses.push_back(
        {.m_frame = 2,
         .m_root = clip.m_rootPositions[2],
         .m_rotations =
             {clip.m_rotations.begin(),
              clip.m_rotations.begin() + static_cast<std::ptrdiff_t>(m_canonical.m_names.size())},
         .m_contacts = {false, false, true, true}});
    ASSERT_TRUE(meetTargets(clip, targets));
    EXPECT_EQ(clip.m_contacts[1], (std::array<bool, FOOT_POINT_COUNT>{true, true, false, false}));
    EXPECT_EQ(clip.m_contacts[2], (std::array<bool, FOOT_POINT_COUNT>{false, false, true, true}));
}

TEST_F(ClipTargetsTest, TakesPosesOverExactlyAndLeavesTheRestAlone) {
    const MotionClip before = glide();
    const ClipTargets targets{
        .m_poses = {otherPose(before, 0), otherPose(before, FRAMES - 1)}, .m_path = {}, .m_limbs = {}};
    MotionClip clip = before;
    const auto errors = meetTargets(clip, targets);
    ASSERT_TRUE(errors) << errors.error().m_message;
    EXPECT_EQ(errors.value().m_place, 0.0);
    EXPECT_LT(errors.value().m_angle, 1e-7);
    for (const PoseTarget& pose : targets.m_poses) {
        EXPECT_TRUE(std::ranges::equal(frameRotations(clip, pose.m_frame), pose.m_rotations, isSame));
        EXPECT_EQ(clip.m_rootPositions[pose.m_frame].y, pose.m_root.y);
    }
    for (std::size_t frame = FADE; frame < FRAMES - FADE; ++frame) {
        EXPECT_TRUE(isSameFrame(clip, before, frame)) << frame;
    }
    EXPECT_LT(largestStep(clip), 0.25);
}

TEST_F(ClipTargetsTest, FadesTheHeightOfAPose) {
    const MotionClip before = glide();
    MotionClip clip = before;
    ASSERT_TRUE(meetTargets(clip, {.m_poses = {otherPose(before, 0)}, .m_path = {}, .m_limbs = {}}));
    for (std::size_t frame = 1; frame < FADE; ++frame) {
        const double lowered = before.m_rootPositions[frame].y - clip.m_rootPositions[frame].y;
        const double loweredBefore = before.m_rootPositions[frame - 1].y - clip.m_rootPositions[frame - 1].y;
        EXPECT_GT(lowered, 0.0) << frame;
        EXPECT_LT(lowered, loweredBefore) << frame;
    }
}

TEST_F(ClipTargetsTest, GoesSmoothlyBetweenPosesCloserThanAFade) {
    const MotionClip before = glide();
    PoseTarget own = otherPose(before, 44);
    std::ranges::copy(frameRotations(before, 44), own.m_rotations.begin());
    MotionClip clip = before;
    ASSERT_TRUE(meetTargets(clip, {.m_poses = {otherPose(before, 40), own}, .m_path = {}, .m_limbs = {}}));
    EXPECT_LT(largestStep(clip), 0.4);
}

TEST_F(ClipTargetsTest, HoldsPosesOfNeighbouringFrames) {
    const MotionClip before = glide();
    ClipTargets targets;
    for (std::size_t frame = 40; frame < 45; ++frame) {
        targets.m_poses.push_back(otherPose(before, frame));
    }
    MotionClip clip = before;
    ASSERT_TRUE(meetTargets(clip, targets));
    for (const PoseTarget& pose : targets.m_poses) {
        EXPECT_TRUE(std::ranges::equal(frameRotations(clip, pose.m_frame), pose.m_rotations, isSame));
    }
}

TEST_F(ClipTargetsTest, LeavesWhereAPoseIsOpenWhenItIsNotPlaced) {
    const MotionClip before = glide();
    PoseTarget pose = otherPose(before, 60);
    pose.m_root = pose.m_root + Vec3d{5.0, 0.0, 5.0};
    pose.m_isPlaced = false;
    MotionClip clip = before;
    ASSERT_TRUE(meetTargets(clip, {.m_poses = {pose}, .m_path = {}, .m_limbs = {}}));
    EXPECT_EQ(clip.m_rootPositions[60].x, before.m_rootPositions[60].x);
    EXPECT_EQ(clip.m_rootPositions[60].z, before.m_rootPositions[60].z);
    EXPECT_EQ(clip.m_rootPositions[60].y, pose.m_root.y);
}

TEST_F(ClipTargetsTest, PassesEveryPointOfAPath) {
    const std::vector<PathTarget> path = {
        {0, 0.0, 0.0}, {20, 0.3, 0.6}, {45, 0.6, 1.0}, {70, 0.2, 1.4}, {89, -0.2, 2.2}};
    MotionClip clip = glide();
    const auto errors = meetTargets(clip, {.m_poses = {}, .m_path = path, .m_limbs = {}});
    ASSERT_TRUE(errors) << errors.error().m_message;
    EXPECT_LT(errors.value().m_place, 1e-5);
    const std::vector<Vec3d> smooth = smoothRootPath(clip.m_rootPositions, clip.m_frameSeconds);
    for (const PathTarget& point : path) {
        EXPECT_NEAR(smooth[point.m_frame].x, point.m_x, 1e-5) << point.m_frame;
        EXPECT_NEAR(smooth[point.m_frame].z, point.m_z, 1e-5) << point.m_frame;
    }
}

TEST_F(ClipTargetsTest, APoseCountsMoreThanAPointOfThePathAtItsFrame) {
    MotionClip clip = glide();
    PoseTarget pose = otherPose(clip, 40);
    pose.m_root = {0.5, pose.m_root.y, 1.0};
    const auto errors = meetTargets(
        clip, {.m_poses = {pose}, .m_path = {{0, 0.0, 0.0}, {40, 3.0, 3.0, 2.0}, {80, 0.0, 2.0}}, .m_limbs = {}});
    ASSERT_TRUE(errors) << errors.error().m_message;
    EXPECT_LT(errors.value().m_place, 1e-5);
    EXPECT_LT(errors.value().m_angle, 1e-7);
    expectNear(clip.m_rootPositions[40], pose.m_root, 1e-9);
    expectNear(clip.m_rootPositions[60], Vec3d{0.25, clip.m_rootPositions[60].y, 1.5}, 0.2);
}

TEST_F(ClipTargetsTest, DoesNotPushABodyThatStandsStill) {
    MotionClip clip = glide();
    ASSERT_TRUE(meetTargets(clip, {.m_poses = {}, .m_path = {{0, 0.0, 0.0}, {89, 1.0, 3.0}}, .m_limbs = {}}));
    for (std::size_t frame = 31; frame <= 50; ++frame) {
        EXPECT_LT(Common::length(clip.m_rootPositions[frame] - clip.m_rootPositions[frame - 1]), 1e-12) << frame;
    }
}

TEST_F(ClipTargetsTest, MovesABodyThatHardlyMovesEvenlyToFarPoints) {
    MotionClip clip = restClip(FRAMES);
    for (std::size_t frame = 40; frame < FRAMES; ++frame) {
        clip.m_rootPositions[frame].x += 0.02;
    }
    const std::vector<PathTarget> path = {{0, 0.0, 0.0}, {30, 0.3, 1.0}, {60, 1.5, 2.0}, {89, 3.0, 2.0}};
    const auto errors = meetTargets(clip, {.m_poses = {}, .m_path = path, .m_limbs = {}});
    ASSERT_TRUE(errors) << errors.error().m_message;
    EXPECT_LT(errors.value().m_place, 1e-5);
    for (std::size_t frame = 1; frame < FRAMES; ++frame) {
        const double step = Common::length(clip.m_rootPositions[frame] - clip.m_rootPositions[frame - 1]);
        EXPECT_LT(step / DATASET_FRAME_SECONDS, 4.0) << frame;
    }
}

TEST_F(ClipTargetsTest, LooksWhereAPointSays) {
    const MotionClip before = glide();
    MotionClip clip = before;
    const auto errors = meetTargets(clip, {.m_poses = {}, .m_path = {{45, 0.0, 1.0, 0.7}}, .m_limbs = {}});
    ASSERT_TRUE(errors) << errors.error().m_message;
    EXPECT_NEAR(rootHeading(clip, 45), 0.7, 1e-9);
    EXPECT_NEAR(rootHeading(clip, 45 + FADE), 0.0, 1e-9);
    EXPECT_LT(errors.value().m_angle, 1e-9);
}

TEST_F(ClipTargetsTest, BringsHandsAndFeetToTheirPlaces) {
    const MotionClip before = glide();
    const Vec3d hand = placeOf(before, 40, "wrist.R") + Vec3d{0.05, 0.25, 0.2};
    const Vec3d foot = placeOf(before, 60, "foot.L") + Vec3d{0.0, 0.2, 0.1};
    MotionClip clip = before;
    const auto errors = meetTargets(
        clip, {.m_poses = {}, .m_path = {}, .m_limbs = {{40, Limb::RIGHT_HAND, hand}, {60, Limb::LEFT_FOOT, foot}}});
    ASSERT_TRUE(errors) << errors.error().m_message;
    expectNear(placeOf(clip, 40, "wrist.R"), hand, 1e-6);
    expectNear(placeOf(clip, 60, "foot.L"), foot, 1e-6);
    EXPECT_LT(errors.value().m_limb, 1e-6);
    expectNear(
        clipWorldPose(clip, 40)[bone("wrist.R")].rotation, clipWorldPose(before, 40)[bone("wrist.R")].rotation, 1e-9);
    EXPECT_TRUE(isSameFrame(clip, before, 40 - FADE));
    EXPECT_TRUE(isSameFrame(clip, before, 60 + FADE));
    EXPECT_LT(largestStep(clip), 0.3);
}

TEST_F(ClipTargetsTest, SaysHowFarAHandStaysFromAPlaceOutOfReach) {
    MotionClip clip = restClip(30);
    const Vec3d shoulder = placeOf(clip, 10, "upperarm01.L");
    const double arm = Common::length(placeOf(clip, 10, "lowerarm01.L") - shoulder) +
                       Common::length(placeOf(clip, 10, "wrist.L") - placeOf(clip, 10, "lowerarm01.L"));
    const auto errors = meetTargets(
        clip, {.m_poses = {}, .m_path = {}, .m_limbs = {{10, Limb::LEFT_HAND, shoulder + Vec3d{0.0, 0.0, 2.0}}}});
    ASSERT_TRUE(errors) << errors.error().m_message;
    EXPECT_NEAR(errors.value().m_limb, 2.0 - arm, 1e-3);
    const Vec3d elbow = placeOf(clip, 10, "lowerarm01.L");
    EXPECT_GT(Common::length(Common::cross(elbow - shoulder, placeOf(clip, 10, "wrist.L") - elbow)), 1e-4);
}

TEST_F(ClipTargetsTest, NeverChangesAPoseForAHand) {
    const MotionClip before = glide();
    const PoseTarget pose = otherPose(before, 40);
    MotionClip clip = before;
    const Vec3d hand = placeOf(before, 43, "wrist.L") + Vec3d{0.0, 0.2, 0.2};
    ASSERT_TRUE(meetTargets(clip, {.m_poses = {pose}, .m_path = {}, .m_limbs = {{43, Limb::LEFT_HAND, hand}}}));
    EXPECT_TRUE(std::ranges::equal(frameRotations(clip, 40), pose.m_rotations, isSame));
    expectNear(placeOf(clip, 43, "wrist.L"), hand, 1e-6);
}

TEST_F(ClipTargetsTest, MeasuresWithoutChanging) {
    const MotionClip clip = glide();
    PoseTarget pose = otherPose(clip, 10);
    const auto errors = measureTargets(clip, {.m_poses = {pose}, .m_path = {{20, 0.0, 5.0}}, .m_limbs = {}});
    ASSERT_TRUE(errors) << errors.error().m_message;
    EXPECT_NEAR(errors.value().m_angle, 1.0, 1e-9);
    EXPECT_NEAR(errors.value().m_place, 5.0 - smoothRootPath(clip.m_rootPositions, clip.m_frameSeconds)[20].z, 1e-9);
}

TEST_F(ClipTargetsTest, RefusesTargetsItCannotMeet) {
    const MotionClip clip = glide();
    const PoseTarget pose = otherPose(clip, 10);
    const auto refusal = [&](const ClipTargets& targets) {
        MotionClip changed = clip;
        const auto errors = meetTargets(changed, targets);
        EXPECT_FALSE(errors);
        EXPECT_TRUE(isSameFrame(changed, clip, 10));
        return errors ? Common::ToolError{} : errors.error();
    };
    EXPECT_THAT(refusal({.m_poses = {pose, pose}, .m_path = {}, .m_limbs = {}}).m_message, HasSubstr("two poses"));
    EXPECT_THAT(
        refusal({.m_poses = {pose}, .m_path = {{FRAMES, 0.0, 0.0}}, .m_limbs = {}}).m_message,
        HasSubstr("after the end"));
    PoseTarget shortPose = pose;
    shortPose.m_rotations.pop_back();
    const Common::ToolError error = refusal({.m_poses = {shortPose}, .m_path = {}, .m_limbs = {}});
    EXPECT_EQ(error.m_code, ToolErrorCode::INVALID_ARGUMENT);
    EXPECT_THAT(error.m_message, HasSubstr("number of bones"));
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
