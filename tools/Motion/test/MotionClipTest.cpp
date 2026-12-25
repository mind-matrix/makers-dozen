#include <gtest/gtest.h>

#include <cmath>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::Vec3d;
using Test::aboutY;
using Test::aboutZ;
using Test::expectNear;

class MotionClipTest : public Test::ClipFixture {};

TEST_F(MotionClipTest, TheClipKeepsTheLightRigAndTheToes) {
    EXPECT_EQ(m_canonical.m_names.size(), 27u);
    EXPECT_EQ(m_canonical.m_names.front(), "root");
    EXPECT_TRUE(findBone(m_canonical, "toe2-1.L"));
    EXPECT_TRUE(findBone(m_canonical, "toe2-1.R"));
    EXPECT_FALSE(findBone(m_canonical, "upperleg02.L")) << "twist bones fold into their parents";
    // A bone whose parent the clip leaves out hangs from the nearest kept ancestor, at its full rest offset.
    const std::size_t knee = bone("lowerleg01.L");
    EXPECT_EQ(m_canonical.m_names[static_cast<std::size_t>(m_canonical.m_parents[knee])], "upperleg01.L");
}

TEST_F(MotionClipTest, ClipsSurviveAJsonRoundTrip) {
    MotionClip clip = restClip(3);
    clip.m_provenance = ClipProvenance{"cmu", "02_01", "CMU", "Carnegie Mellon University", "demo"};
    clip.m_mirrored = true;
    clip.m_loops = true;
    clip.m_hands = "fist";
    rotation(clip, 1, "lowerleg01.L") = aboutY(0.3) * rotation(clip, 1, "lowerleg01.L");
    clip.m_rootPositions[2] = Vec3d{0.25, 0.9, -1.5};
    clip.m_contacts = {{true, true, false, false}, {false, true, true, false}, {false, false, false, true}};
    const auto read = parseClipJson(writeClipJson(clip));
    ASSERT_TRUE(read) << read.error().m_message;
    EXPECT_EQ(read.value().m_skeleton.m_names, clip.m_skeleton.m_names);
    EXPECT_EQ(read.value().m_skeleton.m_parents, clip.m_skeleton.m_parents);
    EXPECT_EQ(read.value().m_contacts, clip.m_contacts);
    EXPECT_EQ(read.value().m_provenance.m_take, "02_01");
    EXPECT_EQ(read.value().m_provenance.m_terms, "demo");
    EXPECT_TRUE(read.value().m_mirrored);
    EXPECT_TRUE(read.value().m_loops);
    EXPECT_EQ(read.value().m_hands, "fist");
    expectNear(read.value().m_rootPositions[2], clip.m_rootPositions[2]);
    for (std::size_t frame = 0; frame < 3; ++frame) {
        const auto expected = clipWorldPose(clip, frame);
        const auto actual = clipWorldPose(read.value(), frame);
        for (std::size_t index = 0; index < expected.size(); ++index) {
            expectNear(actual[index].translation, expected[index].translation, 1e-12);
        }
    }
}

TEST_F(MotionClipTest, RefusesTermsItDoesNotKnow) {
    MotionClip clip = restClip(1);
    clip.m_provenance.m_terms = "someday";
    const auto read = parseClipJson(writeClipJson(clip));
    ASSERT_FALSE(read);
    EXPECT_EQ(read.error().m_code, Common::ToolErrorCode::INVALID_DATA);
}

TEST_F(MotionClipTest, PartOfALoopDoesNotLoop) {
    MotionClip clip = restClip(5);
    clip.m_loops = true;
    EXPECT_TRUE(sliceClip(clip, 0, 5).m_loops);
    EXPECT_FALSE(sliceClip(clip, 0, 4).m_loops);
    EXPECT_FALSE(sliceClip(clip, 1, 5).m_loops);
}

TEST_F(MotionClipTest, RefusesARotationThatIsNotUnitLength) {
    std::string text = writeClipJson(restClip(1));
    const std::size_t first = text.find("\"rotations\":[[") + 14;
    text.replace(first, text.find(',', first) - first, "2.0");
    const auto read = parseClipJson(text);
    ASSERT_FALSE(read);
    EXPECT_EQ(read.error().m_code, Common::ToolErrorCode::INVALID_DATA);
}

TEST_F(MotionClipTest, ResamplingInterpolatesBetweenTheNearestFrames) {
    // 30 fps to 20 fps: the new frame 1 falls halfway between old frames 1 and 2.
    MotionClip clip = restClip(4, 1.0 / 30.0);
    for (std::size_t frame = 0; frame < 4; ++frame) {
        clip.m_rootPositions[frame].z = 0.1 * static_cast<double>(frame);
        rotation(clip, frame, "head") = aboutY(0.2 * static_cast<double>(frame)) * rotation(clip, frame, "head");
    }
    clip.m_contacts = {
        {true, false, false, false},
        {true, false, false, false},
        {false, false, false, false},
        {false, false, false, false}};
    const MotionClip resampled = resampleClip(clip, 1.0 / 20.0);
    ASSERT_EQ(frameCount(resampled), 3u);
    EXPECT_DOUBLE_EQ(resampled.m_frameSeconds, 1.0 / 20.0);
    EXPECT_NEAR(resampled.m_rootPositions[1].z, 0.15, 1e-12);
    EXPECT_NEAR(resampled.m_rootPositions[2].z, 0.3, 1e-12);
    const std::size_t head = bone("head");
    const Mat3d turn = Common::transpose(m_canonical.m_rest[head].rotation) *
                       resampled.m_rotations[1 * m_canonical.m_names.size() + head];
    EXPECT_NEAR(rotationAngle(turn), 0.3, 1e-9);
    ASSERT_EQ(resampled.m_contacts.size(), 3u);
    EXPECT_TRUE(resampled.m_contacts[0][0]);
    EXPECT_TRUE(resampled.m_contacts[1][0]) << "old frame 1 lies within half a new frame";
    EXPECT_FALSE(resampled.m_contacts[2][0]);
}

TEST_F(MotionClipTest, AContactStartsAndEndsWithinHalfAFrameOfItsTrueTimesAt30FramesASecond) {
    constexpr double SOURCE_SECONDS = 1.0 / 120.0;
    for (std::size_t offset = 0; offset < 4; ++offset) {
        SCOPED_TRACE(offset);
        const std::size_t landing = 40 + offset;
        const std::size_t lift = 81 + offset;
        MotionClip clip = restClip(121, SOURCE_SECONDS);
        clip.m_contacts.assign(121, {false, false, false, false});
        for (std::size_t frame = landing; frame <= lift; ++frame) {
            clip.m_contacts[frame][2] = true;
        }
        const MotionClip resampled = resampleClip(clip, DATASET_FRAME_SECONDS);
        ASSERT_EQ(frameCount(resampled), 31u);
        std::size_t first = 0;
        while (first < 31 && !resampled.m_contacts[first][2]) {
            ++first;
        }
        std::size_t last = first;
        while (last + 1 < 31 && resampled.m_contacts[last + 1][2]) {
            ++last;
        }
        EXPECT_NEAR(
            static_cast<double>(first) / 30.0, static_cast<double>(landing) * SOURCE_SECONDS, 0.5 / 30.0 + 1e-9);
        EXPECT_NEAR(static_cast<double>(last) / 30.0, static_cast<double>(lift) * SOURCE_SECONDS, 0.5 / 30.0 + 1e-9);
        EXPECT_FALSE(resampled.m_contacts[first][0]);
    }
}

TEST_F(MotionClipTest, SlicingKeepsTheChosenFrames) {
    MotionClip clip = restClip(5);
    for (std::size_t frame = 0; frame < 5; ++frame) {
        clip.m_rootPositions[frame].x = static_cast<double>(frame);
    }
    clip.m_contacts.assign(5, {false, false, false, false});
    clip.m_contacts[3][1] = true;
    const MotionClip slice = sliceClip(clip, 2, 4);
    ASSERT_EQ(frameCount(slice), 2u);
    EXPECT_DOUBLE_EQ(slice.m_rootPositions[0].x, 2.0);
    EXPECT_EQ(slice.m_rotations.size(), 2 * m_canonical.m_names.size());
    EXPECT_TRUE(slice.m_contacts[1][1]);
}

TEST_F(MotionClipTest, MirroringMovesALeftArmRaiseToTheRightArm) {
    MotionClip clip = restClip(1);
    const std::size_t leftArm = bone("upperarm01.L");
    const std::size_t parent = static_cast<std::size_t>(m_canonical.m_parents[leftArm]);
    // Raise the left arm 45 degrees about the world Z axis.
    clip.m_rotations[leftArm] =
        Common::transpose(m_rest[parent].rotation) * aboutZ(0.785398) * m_rest[leftArm].rotation;
    clip.m_rootPositions[0].x = 0.3;
    clip.m_contacts = {{true, false, false, true}};
    const MotionClip mirror = mirrorClip(clip);
    EXPECT_TRUE(mirror.m_mirrored);
    const auto world = clipWorldPose(mirror, 0);
    const Vec3d shoulder = m_rest[bone("upperarm01.R")].translation - m_rest[0].translation;
    const Vec3d arm = m_rest[bone("wrist.R")].translation - m_rest[bone("upperarm01.R")].translation;
    // The right arm turns the other way about Z; the left one is back at rest; the root moved to -X.
    expectNear(world[bone("wrist.R")].translation, mirror.m_rootPositions[0] + shoulder + aboutZ(-0.785398) * arm);
    expectNear(
        world[bone("wrist.L")].translation,
        m_rest[bone("wrist.L")].translation + Vec3d{-0.3 - m_rest[0].translation.x * 2.0, 0.0, 0.0});
    EXPECT_EQ(mirror.m_contacts[0], (std::array<bool, 4>{false, true, true, false}));
}

TEST_F(MotionClipTest, MirroringTwiceGivesTheClipBack) {
    MotionClip clip = restClip(2);
    rotation(clip, 1, "lowerarm01.L") = aboutY(0.7) * rotation(clip, 1, "lowerarm01.L");
    rotation(clip, 1, "spine03") = aboutZ(0.2) * rotation(clip, 1, "spine03");
    clip.m_rootPositions[1] = Vec3d{0.4, 0.8, 0.2};
    const MotionClip twice = mirrorClip(mirrorClip(clip));
    EXPECT_FALSE(twice.m_mirrored);
    for (std::size_t frame = 0; frame < 2; ++frame) {
        const auto expected = clipWorldPose(clip, frame);
        const auto actual = clipWorldPose(twice, frame);
        for (std::size_t index = 0; index < expected.size(); ++index) {
            expectNear(actual[index].translation, expected[index].translation);
        }
    }
}

TEST(RotationHelpersTest, RotationBetweenTakesOneDirectionOntoTheOther) {
    const Vec3d from = Common::normalize(Vec3d{1.0, 2.0, 3.0});
    const Vec3d to = Common::normalize(Vec3d{-2.0, 0.5, 1.0});
    expectNear(rotationBetween(from, to) * from, to);
    expectNear(rotationBetween(from, -from) * from, -from);
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
