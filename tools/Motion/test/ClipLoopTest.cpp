#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <string>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/ClipLoop.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::RigidTransform;
using Common::Vec3d;
using Test::aboutX;
using Test::aboutY;
using Test::expectNear;

constexpr double FRAME_SECONDS = 1.0 / 30.0;
/// The frames of one swing of the legs there and back.
constexpr std::size_t PERIOD = 36;

class ClipLoopTest : public Test::ClipFixture {
protected:
    /// The canonical body going forward at 1 m/s with its thighs swinging against each other, turning `bend` radians
    /// a second, and one arm rising by `drift` radians a second.
    [[nodiscard]] MotionClip stride(std::size_t frames, double bend = 0.0, double drift = 0.0) const {
        MotionClip clip = restClip(frames);
        clip.m_frameSeconds = FRAME_SECONDS;
        clip.m_contacts.assign(frames, {false, false, false, false});
        const std::size_t bones = m_canonical.m_names.size();
        Vec3d place = clip.m_rootPositions[0];
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const double seconds = static_cast<double>(frame) * FRAME_SECONDS;
            const double swing =
                0.5 * std::sin(2.0 * std::numbers::pi * static_cast<double>(frame) / static_cast<double>(PERIOD));
            Mat3d* row = clip.m_rotations.data() + frame * bones;
            row[bone("upperleg01.L")] = row[bone("upperleg01.L")] * aboutX(swing);
            row[bone("upperleg01.R")] = row[bone("upperleg01.R")] * aboutX(-swing);
            row[bone("upperarm01.L")] = row[bone("upperarm01.L")] * aboutX(drift * seconds);
            row[0] = aboutY(bend * seconds) * row[0];
            clip.m_rootPositions[frame] = place;
            place = place + aboutY(bend * seconds) * Vec3d{0.0, 0.0, FRAME_SECONDS};
        }
        return clip;
    }
};

TEST_F(ClipLoopTest, AStrideLoopsOverItsOwnLength) {
    const auto cut = findLoop(stride(100), 1.1);
    ASSERT_TRUE(cut) << cut.error().m_message;
    EXPECT_EQ(cut.value().m_last - cut.value().m_first, PERIOD);
    EXPECT_NEAR(cut.value().m_poseGap, 0.0, 1e-9);
    EXPECT_NEAR(cut.value().m_speedGap, 0.0, 1e-9);
}

TEST_F(ClipLoopTest, AStrideOnACurveLoopsToo) {
    const auto cut = findLoop(stride(100, 0.8), 1.2);
    ASSERT_TRUE(cut) << cut.error().m_message;
    EXPECT_EQ(cut.value().m_last - cut.value().m_first, PERIOD);
}

TEST_F(ClipLoopTest, FeetThatTouchTheGroundAtOneEndOnlyMakeAWorseCut) {
    MotionClip clip = stride(2 * PERIOD + 1);
    for (std::size_t frame = 0; frame < PERIOD - 2; ++frame) {
        clip.m_contacts[frame] = {true, true, true, true};
    }
    const auto cut = findLoop(clip, 1.2);
    ASSERT_TRUE(cut) << cut.error().m_message;
    EXPECT_GE(cut.value().m_first, PERIOD - 2);
}

TEST_F(ClipLoopTest, AMotionThatNeverComesBackIsRefusedWithTheClosestCut) {
    const auto cut = findLoop(stride(100, 0.0, 1.0), 1.2);
    ASSERT_FALSE(cut);
    EXPECT_EQ(cut.error().m_code, Common::ToolErrorCode::UNSUPPORTED);
    EXPECT_NE(cut.error().m_message.find("s apart and still differ by"), std::string::npos) << cut.error().m_message;
}

TEST_F(ClipLoopTest, AClipShorterThanThePassIsRefused) {
    const auto cut = findLoop(stride(20), 1.2);
    ASSERT_FALSE(cut);
    EXPECT_EQ(cut.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

TEST_F(ClipLoopTest, AClosedLoopEndsWhereItsNextPassStarts) {
    MotionClip clip = stride(PERIOD + 9, 0.8, 0.1);
    for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
        clip.m_rootPositions[frame].y += 0.001 * static_cast<double>(frame);
    }
    clip.m_contacts[4] = {true, false, false, true};
    const MotionClip loop = closeLoop(clip, LoopCut{4, 4 + PERIOD});
    ASSERT_EQ(frameCount(loop), PERIOD + 1);
    EXPECT_TRUE(loop.m_loops);
    EXPECT_EQ(loop.m_contacts.back(), loop.m_contacts.front());
    const GroundMove pass = passOf(loop);
    EXPECT_NEAR(pass.m_turn, 0.8 * PERIOD * FRAME_SECONDS, 1e-9);
    const std::vector<RigidTransform> start = clipWorldPose(movedClip(loop, pass), 0);
    const std::vector<RigidTransform> end = clipWorldPose(loop, PERIOD);
    for (std::size_t index = 0; index < start.size(); ++index) {
        SCOPED_TRACE(m_canonical.m_names[index]);
        expectNear(end[index].translation, start[index].translation);
        expectNear(end[index].rotation, start[index].rotation);
    }
}

TEST_F(ClipLoopTest, ClosingALoopSpreadsWhatIsMissingEvenly) {
    const MotionClip clip = stride(PERIOD + 1, 0.0, 0.1);
    const MotionClip loop = closeLoop(clip, LoopCut{0, PERIOD});
    const std::size_t bones = m_canonical.m_names.size();
    const double missing = 0.1 * PERIOD * FRAME_SECONDS;
    for (const std::size_t frame : {PERIOD / 4, PERIOD / 2, PERIOD}) {
        const std::size_t arm = frame * bones + bone("upperarm01.L");
        const Mat3d change = Common::transpose(clip.m_rotations[arm]) * loop.m_rotations[arm];
        EXPECT_NEAR(rotationAngle(change), missing * static_cast<double>(frame) / PERIOD, 1e-7);
    }
}

TEST_F(ClipLoopTest, ASmoothStrideHasNoJoltAtItsSeam) {
    const auto jolt = seamJolt(closeLoop(stride(PERIOD + 1, 0.8), LoopCut{0, PERIOD}));
    ASSERT_TRUE(jolt) << jolt.error().m_message;
    EXPECT_GT(jolt.value(), 0.0);
    EXPECT_LE(jolt.value(), 1.0);
}

TEST_F(ClipLoopTest, AStrideCutShortJoltsAtItsSeam) {
    const auto jolt = seamJolt(closeLoop(stride(PERIOD + 1), LoopCut{0, PERIOD / 4}));
    ASSERT_TRUE(jolt) << jolt.error().m_message;
    EXPECT_GT(jolt.value(), 2.0);
}

TEST_F(ClipLoopTest, AGroundMoveTakesOneBodyOverTheOther) {
    const RigidTransform from{aboutY(0.3) * aboutX(0.2), Vec3d{1.0, 0.9, 2.0}};
    const GroundMove move{2.5, -0.4, 0.7};
    const GroundMove found = groundMove(from, Common::compose(toTransform(move), from));
    EXPECT_NEAR(found.m_turn, move.m_turn, 1e-12);
    EXPECT_NEAR(found.m_x, move.m_x, 1e-12);
    EXPECT_NEAR(found.m_z, move.m_z, 1e-12);
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
