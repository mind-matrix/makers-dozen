#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/Cleanup.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::Vec3d;
using Test::aboutX;
using Test::aboutY;

class CleanupTest : public Test::ClipFixture {};

TEST_F(CleanupTest, FeetStandingStillAtRestHeightTouchTheGround) {
    MotionClip clip = restClip(10);
    ASSERT_TRUE(findFootContacts(clip));
    ASSERT_EQ(clip.m_contacts.size(), 10u);
    for (const auto& frame : clip.m_contacts) {
        EXPECT_EQ(frame, (std::array<bool, 4>{true, true, true, true}));
    }
}

TEST_F(CleanupTest, LiftedFeetDoNotTouchTheGround) {
    MotionClip clip = restClip(10);
    for (std::size_t frame = 4; frame < 10; ++frame) {
        clip.m_rootPositions[frame].y += 0.2;
    }
    ASSERT_TRUE(findFootContacts(clip));
    EXPECT_TRUE(clip.m_contacts[2][0]);
    EXPECT_FALSE(clip.m_contacts[6][0]);
    EXPECT_FALSE(clip.m_contacts[6][3]);
}

TEST_F(CleanupTest, SlidingFeetDoNotTouchTheGround) {
    // The whole body glides forward at 1 m/s with its feet at rest height.
    MotionClip clip = restClip(10);
    for (std::size_t frame = 0; frame < 10; ++frame) {
        clip.m_rootPositions[frame].z += static_cast<double>(frame) * clip.m_frameSeconds;
    }
    ASSERT_TRUE(findFootContacts(clip));
    for (const auto& frame : clip.m_contacts) {
        EXPECT_EQ(frame, (std::array<bool, 4>{false, false, false, false}));
    }
}

TEST_F(CleanupTest, AOneFrameTouchIsDroppedAsNoise) {
    MotionClip clip = restClip(9);
    for (std::size_t frame = 0; frame < 9; ++frame) {
        if (frame != 4) {
            clip.m_rootPositions[frame].y += 0.2;
        }
    }
    ASSERT_TRUE(findFootContacts(clip));
    EXPECT_FALSE(clip.m_contacts[4][0]);
}

TEST_F(CleanupTest, LevellingPutsTheFeetOnTheGroundIgnoringAFewLowFrames) {
    MotionClip clip = restClip(40);
    for (Vec3d& position : clip.m_rootPositions) {
        position.y -= 0.1;
    }
    clip.m_rootPositions[7].y -= 0.5;
    const auto up = levelGround(clip);
    ASSERT_TRUE(up);
    EXPECT_NEAR(up.value(), 0.1, 1e-9);
    EXPECT_NEAR(clip.m_rootPositions[0].y, m_canonical.m_rest[0].translation.y, 1e-9);
}

TEST_F(CleanupTest, TrimmingCutsTheCalibrationPoseAndAMarginAtBothEnds) {
    // 10 frames of calibration, 40 of motion, 10 of calibration, at 20 fps (a 0.5 s margin is 10 frames).
    MotionClip clip = restClip(60, 1.0 / 20.0);
    const std::size_t bones = m_canonical.m_names.size();
    std::vector<Mat3d> calibration(clip.m_rotations.begin(), clip.m_rotations.begin() + static_cast<long>(bones));
    for (std::size_t frame = 10; frame < 50; ++frame) {
        for (std::size_t index = 1; index < bones; ++index) {
            clip.m_rotations[frame * bones + index] = aboutY(0.5) * clip.m_rotations[frame * bones + index];
        }
    }
    const auto [first, last] = trimmedRange(clip, calibration);
    EXPECT_EQ(first, 20u);
    EXPECT_EQ(last, 40u);
}

TEST_F(CleanupTest, OneBoneFarFromTheCalibrationPoseIsEnoughToKeepAFrame) {
    // The arms come down from the calibration pose while every other bone holds still.
    MotionClip clip = restClip(30, 1.0 / 20.0);
    const std::size_t bones = m_canonical.m_names.size();
    std::vector<Mat3d> calibration(clip.m_rotations.begin(), clip.m_rotations.begin() + static_cast<long>(bones));
    for (std::size_t frame = 5; frame < 30; ++frame) {
        rotation(clip, frame, "upperarm01.L") = aboutX(1.2) * rotation(clip, frame, "upperarm01.L");
    }
    const auto [first, last] = trimmedRange(clip, calibration);
    EXPECT_EQ(first, 15u);
    EXPECT_EQ(last, 30u);
}

TEST_F(CleanupTest, AClipWithoutCalibrationKeepsEveryFrame) {
    MotionClip clip = restClip(30);
    std::vector<Mat3d> calibration(m_canonical.m_names.size(), aboutY(1.0));
    const auto [first, last] = trimmedRange(clip, calibration);
    EXPECT_EQ(first, 0u);
    EXPECT_EQ(last, 30u);
}

TEST_F(CleanupTest, ABoneFlippingInOneFrameIsAGlitch) {
    MotionClip clip = restClip(5);
    EXPECT_TRUE(findGlitches(clip).empty());
    rotation(clip, 3, "wrist.L") = aboutY(3.0) * rotation(clip, 3, "wrist.L");
    const std::vector<Glitch> glitches = findGlitches(clip);
    ASSERT_EQ(glitches.size(), 2u);
    EXPECT_EQ(glitches[0].m_frame, 3u);
    EXPECT_EQ(glitches[1].m_frame, 4u);
    EXPECT_NE(glitches[0].m_problem.find("wrist.L"), std::string::npos);
}

TEST_F(CleanupTest, ARootJumpingMetresInOneFrameIsAGlitch) {
    MotionClip clip = restClip(5);
    clip.m_rootPositions[2].x += 2.0;
    EXPECT_EQ(findGlitches(clip).size(), 2u);
}

TEST_F(CleanupTest, SegmentsAreCutWhereTheBodyMovesLeast) {
    // 25 s at 20 fps, walking at 1 m/s but for pauses around 7 s and 15 s.
    MotionClip clip = restClip(500, 1.0 / 20.0);
    double z = 0.0;
    for (std::size_t frame = 0; frame < 500; ++frame) {
        const bool paused = (frame >= 139 && frame <= 141) || (frame >= 299 && frame <= 301);
        if (frame > 0 && !(paused && frame != 139 && frame != 299)) {
            z += clip.m_frameSeconds;
        }
        clip.m_rootPositions[frame].z = z;
    }
    const auto segments = segmentClip(clip);
    ASSERT_EQ(segments.size(), 3u);
    EXPECT_EQ(segments[0], (std::pair<std::size_t, std::size_t>{0, 140}));
    EXPECT_EQ(segments[1], (std::pair<std::size_t, std::size_t>{140, 300}));
    EXPECT_EQ(segments[2], (std::pair<std::size_t, std::size_t>{300, 500}));
}

TEST_F(CleanupTest, SegmentsStayWithinTheirLengthsAndDropAShortTail) {
    // 21 s at 20 fps of steady motion: two 10 s segments, and a 1 s tail too short to keep.
    MotionClip clip = restClip(421, 1.0 / 20.0);
    for (std::size_t frame = 0; frame < 421; ++frame) {
        clip.m_rootPositions[frame].z = static_cast<double>(frame) * clip.m_frameSeconds;
    }
    for (const auto& [first, last] : segmentClip(clip)) {
        EXPECT_GE(last - first, 40u);
        EXPECT_LE(last - first, 200u);
    }
}

TEST_F(CleanupTest, AShortClipStaysWholeUnlessItIsVeryShort) {
    using Segments = std::vector<std::pair<std::size_t, std::size_t>>;
    EXPECT_EQ(segmentClip(restClip(30, 1.0 / 20.0)), (Segments{{0, 30}}));
    EXPECT_TRUE(segmentClip(restClip(19, 1.0 / 20.0)).empty());
}

TEST_F(CleanupTest, AMirrorImageKeepsItsFeetForwardsAndAWrongMirrorDoesNot) {
    const MotionClip clip = restClip(10);
    EXPECT_DOUBLE_EQ(backwardFeet(clip), 0.0);
    EXPECT_DOUBLE_EQ(backwardFeet(mirrorClip(clip)), 0.0);
    // Reflected front to back and not left to right, the feet turn away from where the trunk faces.
    MotionClip wrong = clip;
    for (std::size_t frame = 0; frame < frameCount(wrong); ++frame) {
        turnInWorld(wrong, frame, "foot.L", aboutY(std::numbers::pi));
        turnInWorld(wrong, frame, "foot.R", aboutY(std::numbers::pi));
    }
    EXPECT_DOUBLE_EQ(backwardFeet(wrong), 1.0);
}

TEST_F(CleanupTest, ALoopPlaysOnEndWithoutAGapOrARepeatedFrame) {
    MotionClip pass = restClip(11);
    for (std::size_t frame = 0; frame < 11; ++frame) {
        pass.m_rootPositions[frame].x += 0.05 * static_cast<double>(frame);
    }
    const auto repeated = repeatLoop(pass, 1.2);
    ASSERT_TRUE(repeated) << repeated.error().m_message;
    // Ten steps of 1/30 s a pass: four passes are the first to last 1.2 s.
    ASSERT_EQ(frameCount(repeated.value()), 41u);
    for (std::size_t frame = 0; frame < 41; ++frame) {
        EXPECT_NEAR(
            repeated.value().m_rootPositions[frame].x - pass.m_rootPositions[0].x,
            0.05 * static_cast<double>(frame),
            1e-12);
    }
}

TEST_F(CleanupTest, ATakeThatEndsInAnotherPoseIsNoLoop) {
    MotionClip pass = restClip(11);
    rotation(pass, 10, "head") = aboutX(0.2) * rotation(pass, 10, "head");
    const auto repeated = repeatLoop(pass, 1.0);
    ASSERT_FALSE(repeated);
    EXPECT_NE(repeated.error().m_message.find("head"), std::string::npos) << repeated.error().m_message;
}

TEST_F(CleanupTest, FeetOfALyingBodyDoNotCount) {
    // On its back, its feet on the floor and pulled up so that the toes point back over the shins.
    MotionClip clip = restClip(4);
    for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
        clip.m_rootPositions[frame].y = 0.06;
        rotation(clip, frame, m_canonical.m_names[0]) = aboutX(-1.45) * m_canonical.m_rest[0].rotation;
        turnInWorld(clip, frame, "foot.L", aboutX(-0.9));
        turnInWorld(clip, frame, "foot.R", aboutX(-0.9));
    }
    EXPECT_DOUBLE_EQ(backwardFeet(clip), 0.0);
}

TEST_F(CleanupTest, AFootKickedUpBehindTheBodyDoesNotCount) {
    MotionClip clip = restClip(4);
    for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
        turnInWorld(clip, frame, "lowerleg01.R", aboutX(2.6));
    }
    EXPECT_DOUBLE_EQ(backwardFeet(clip), 0.0);
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
