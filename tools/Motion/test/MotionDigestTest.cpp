#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/MotionDigest.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::Vec3d;
using Test::aboutX;
using Test::aboutY;
using Test::aboutZ;

constexpr double RADIANS = std::numbers::pi / 180.0;
constexpr std::size_t FRAMES = 91;
constexpr double SECONDS = 3.0;

class MotionDigestTest : public Test::ClipFixture {
protected:
    /// The rest pose carried along the ground with `velocity` (metres a second), its whole body turned by
    /// `degrees` to the left over the clip.
    [[nodiscard]] MotionClip carried(const Vec3d& velocity, double degrees = 0.0) const {
        MotionClip clip = restClip(FRAMES);
        for (std::size_t frame = 0; frame < FRAMES; ++frame) {
            const double part = static_cast<double>(frame) / static_cast<double>(FRAMES - 1);
            clip.m_rootPositions[frame] = clip.m_rootPositions[frame] + velocity * (part * SECONDS);
            Mat3d& root = rotation(clip, frame, m_canonical.m_names[0]);
            root = aboutY(degrees * part * RADIANS) * root;
        }
        return clip;
    }

    /// Turns the bone `name` of every frame of `clip` by `turn(part)` in the world, `part` going from 0 to 1.
    template <typename Turn>
    void pose(MotionClip& clip, std::string_view name, Turn turn) const {
        const auto parent = static_cast<std::size_t>(m_canonical.m_parents[bone(name)]);
        for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
            const double part = static_cast<double>(frame) / static_cast<double>(frameCount(clip) - 1);
            const std::vector<Common::RigidTransform> world = clipWorldPose(clip, frame);
            rotation(clip, frame, name) =
                Common::transpose(world[parent].rotation) * turn(part) * world[bone(name)].rotation;
        }
    }

    /// The rest pose raising one arm to the side, up over the head.
    [[nodiscard]] MotionClip armRaised(std::string_view name, double sign) const {
        MotionClip clip = restClip(FRAMES);
        pose(clip, name, [&](double part) { return aboutZ(sign * 2.0 * part); });
        return clip;
    }

    [[nodiscard]] MotionDigest digest(const MotionClip& clip) const {
        const auto facts = clipDigest(clip);
        EXPECT_TRUE(facts) << facts.error().m_message;
        return facts ? facts.value() : MotionDigest{};
    }
};

TEST_F(MotionDigestTest, SaysHowFarAndToWhichSideABodyTurns) {
    const MotionClip clip = carried({}, 90.0);
    const MotionDigest facts = digest(clip);
    EXPECT_NEAR(facts.m_turn, 90.0, 1e-6);
    EXPECT_NEAR(facts.m_turnedTo[0], 90.0, 1e-6);
    EXPECT_NEAR(facts.m_turnedTo[1], 0.0, 1e-6);
    const MotionDigest mirrored = digest(mirrorClip(clip));
    EXPECT_NEAR(mirrored.m_turn, -90.0, 1e-6);
    EXPECT_NEAR(mirrored.m_turnedTo[1], 90.0, 1e-6);
}

TEST_F(MotionDigestTest, CountsAWholeTurnPastTheHalfCircle) {
    EXPECT_NEAR(digest(carried({}, 270.0)).m_turn, 270.0, 1e-6);
}

TEST_F(MotionDigestTest, SaysWhichHandIsRaisedAndMoves) {
    const double shoulder = m_rest[bone("upperarm01.R")].translation.y;
    const MotionClip clip = armRaised("upperarm01.R", -1.0);
    const MotionDigest facts = digest(clip);
    EXPECT_GT(facts.m_highestHand[1], shoulder);
    EXPECT_NEAR(facts.m_highestHand[0], m_rest[bone("wrist.L")].translation.y, 1e-6);
    // The wrist goes round the shoulder, seen from the front, by 2 radians.
    const Vec3d arm = m_rest[bone("wrist.R")].translation - m_rest[bone("upperarm01.R")].translation;
    EXPECT_NEAR(facts.m_handTravel[1], 2.0 * std::hypot(arm.x, arm.y), 1e-3);
    EXPECT_NEAR(facts.m_handTravel[0], 0.0, 1e-6);
    const MotionDigest mirrored = digest(mirrorClip(clip));
    EXPECT_GT(mirrored.m_highestHand[0], shoulder);
    EXPECT_NEAR(mirrored.m_handTravel[1], 0.0, 1e-6);
}

TEST_F(MotionDigestTest, SaysHowLowACrouchGoesAndWhereItEnds) {
    MotionClip clip = restClip(FRAMES);
    const double thigh =
        Common::length(m_rest[bone("lowerleg01.L")].translation - m_rest[bone("upperleg01.L")].translation);
    const double shin = Common::length(m_rest[bone("foot.L")].translation - m_rest[bone("lowerleg01.L")].translation);
    constexpr double BEND = 60.0 * RADIANS;
    for (const std::string side : {".L", ".R"}) {
        pose(clip, "upperleg01" + side, [&](double part) { return aboutX(-BEND * part); });
        pose(clip, "lowerleg01" + side, [&](double part) { return aboutX(2.0 * BEND * part); });
        pose(clip, "foot" + side, [&](double part) { return aboutX(-BEND * part); });
    }
    const double drop = (thigh + shin) * (1.0 - std::cos(BEND));
    for (std::size_t frame = 0; frame < FRAMES; ++frame) {
        clip.m_rootPositions[frame].y -= drop * static_cast<double>(frame) / static_cast<double>(FRAMES - 1);
    }
    const MotionDigest facts = digest(clip);
    EXPECT_NEAR(facts.m_lowestHips, 1.0 - drop / m_rest[0].translation.y, 1e-6);
    EXPECT_EQ(facts.m_startPosture, Posture::STANDING);
    EXPECT_EQ(facts.m_endPosture, Posture::CROUCHING);
}

TEST_F(MotionDigestTest, TellsSittingKneelingAndBendingFromCrouching) {
    const double shin = m_rest[bone("lowerleg01.L")].translation.y;
    MotionClip sitting = restClip(3);
    MotionClip kneeling = restClip(3);
    MotionClip bent = restClip(3);
    for (std::size_t frame = 0; frame < 3; ++frame) {
        for (const std::string side : {".L", ".R"}) {
            // Thighs level and shins upright on a chair; shins level on the floor.
            turnInWorld(sitting, frame, "upperleg01" + side, aboutX(-std::numbers::pi / 2.0));
            turnInWorld(sitting, frame, "lowerleg01" + side, aboutX(std::numbers::pi / 2.0));
            turnInWorld(kneeling, frame, "lowerleg01" + side, aboutX(std::numbers::pi / 2.0));
        }
        sitting.m_rootPositions[frame].y = shin + 0.05;
        kneeling.m_rootPositions[frame].y -= shin - 0.06;
        turnInWorld(bent, frame, "spine05", aboutX(1.2));
    }
    EXPECT_EQ(digest(sitting).m_startPosture, Posture::SITTING);
    EXPECT_EQ(digest(kneeling).m_startPosture, Posture::KNEELING);
    EXPECT_EQ(digest(bent).m_startPosture, Posture::BENT);
}

TEST_F(MotionDigestTest, TellsALyingBodyFaceUpFromFaceDown) {
    for (const double sign : {-1.0, 1.0}) {
        MotionClip clip = restClip(3);
        for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
            Mat3d& root = rotation(clip, frame, m_canonical.m_names[0]);
            root = aboutX(sign * std::numbers::pi / 2.0) * root;
            clip.m_rootPositions[frame].y = 0.12;
        }
        EXPECT_EQ(digest(clip).m_endPosture, sign < 0.0 ? Posture::LYING_FACE_UP : Posture::LYING_FACE_DOWN);
    }
}

TEST_F(MotionDigestTest, SaysWhichWayABodyGoesSeenFromItself) {
    struct Case {
        Vec3d m_velocity;
        Direction m_direction;
    };
    // The body's left is +X.
    for (const Case& go :
         {Case{{0.0, 0.0, 1.0}, Direction::FORWARD},
          Case{{0.0, 0.0, -1.0}, Direction::BACKWARD},
          Case{{1.0, 0.0, 0.0}, Direction::LEFT},
          Case{{-1.0, 0.0, 0.0}, Direction::RIGHT}}) {
        const MotionDigest facts = digest(carried(go.m_velocity));
        ASSERT_EQ(facts.m_phases.size(), 1u);
        EXPECT_EQ(facts.m_phases[0].m_direction, go.m_direction);
        EXPECT_EQ(facts.m_phases[0].m_gait, Gait::WALK);
        // Smoothing the path draws its ends in by about a quarter of a metre each.
        EXPECT_NEAR(facts.m_travelled[static_cast<std::size_t>(go.m_direction)], 3.0, 0.5);
    }
    EXPECT_EQ(digest(carried({0.0, 0.0, 3.0})).m_phases.at(0).m_gait, Gait::RUN);
    EXPECT_EQ(digest(carried({})).m_phases.at(0).m_gait, Gait::STILL);
}

TEST_F(MotionDigestTest, SplitsAClipWhereTheBodyStopsAndTurnsBack) {
    MotionClip clip = restClip(181);
    for (std::size_t frame = 0; frame < 181; ++frame) {
        const double time = static_cast<double>(frame) / 30.0;
        clip.m_rootPositions[frame].z = time < 2.0 ? time : time < 4.0 ? 2.0 : 6.0 - time;
    }
    const std::vector<MotionPhase> phases = digest(clip).m_phases;
    ASSERT_EQ(phases.size(), 3u);
    EXPECT_EQ(phases[0].m_direction, Direction::FORWARD);
    EXPECT_EQ(phases[1].m_gait, Gait::STILL);
    EXPECT_EQ(phases[2].m_direction, Direction::BACKWARD);
    EXPECT_NEAR(static_cast<double>(phases[1].m_first), 60.0, 12.0);
    EXPECT_EQ(phases[2].m_last, 181u);
}

TEST_F(MotionDigestTest, CountsStepsAndTimeInTheAir) {
    MotionClip clip = restClip(FRAMES);
    // Off the ground from frame 30 to 44, half a second.
    for (std::size_t frame = 30; frame < 45; ++frame) {
        clip.m_rootPositions[frame].y += 0.2;
    }
    const MotionDigest facts = digest(clip);
    EXPECT_NEAR(facts.m_longestFlight, 0.5, 1e-9);
    EXPECT_NEAR(facts.m_flightShare, 15.0 / 91.0, 1e-9);
    EXPECT_NEAR(facts.m_stepsPerSecond, 2.0 / SECONDS, 1e-9);
    EXPECT_NEAR(facts.m_footClearance, 0.0, 1e-9);
}

TEST_F(MotionDigestTest, FeetThatFloatWhileTheHipsStayLevelAreNotInTheAir) {
    MotionClip clip = restClip(FRAMES);
    for (std::size_t frame = 30; frame < FRAMES; ++frame) {
        clip.m_rootPositions[frame].y += 0.07;
    }
    const MotionDigest facts = digest(clip);
    EXPECT_EQ(facts.m_longestFlight, 0.0);
    EXPECT_EQ(facts.m_flightShare, 0.0);
}

TEST_F(MotionDigestTest, RefusesASkeletonWithoutHands) {
    MotionClip clip = restClip(2);
    clip.m_skeleton.m_names[bone("wrist.L")] = "other";
    EXPECT_FALSE(clipDigest(clip));
}

class CaptionDisagreementTest : public MotionDigestTest {
protected:
    [[nodiscard]] std::string problem(std::string_view caption, const MotionClip& clip) const {
        const std::vector<std::string> problems = captionDisagreements(caption, digest(clip));
        EXPECT_LE(problems.size(), 1u);
        return problems.empty() ? "" : problems.front();
    }
};

TEST_F(CaptionDisagreementTest, ATurnToTheOtherSide) {
    const MotionClip left = carried({}, 90.0);
    EXPECT_EQ(problem("a person turns left on the spot", left), "");
    EXPECT_EQ(problem("a person turns right on the spot", left), "it turns right, but the body does not");
    EXPECT_EQ(problem("a person turns right", mirrorClip(left)), "");
}

TEST_F(CaptionDisagreementTest, TheOtherHand) {
    const MotionClip right = armRaised("upperarm01.R", -1.0);
    EXPECT_EQ(problem("someone raises their right hand", right), "");
    EXPECT_NE(problem("someone raises their left hand", right), "");
    EXPECT_EQ(problem("someone raises their left hand", mirrorClip(right)), "");
}

TEST_F(CaptionDisagreementTest, TheOtherLeg) {
    MotionClip kick = restClip(FRAMES);
    pose(kick, "upperleg01.R", [](double part) { return aboutX(-1.2 * part); });
    EXPECT_EQ(problem("someone lifts their right leg", kick), "");
    EXPECT_EQ(problem("someone lifts their left leg", kick), "it names the left leg, but the right one moves");
}

TEST_F(CaptionDisagreementTest, AWalkThatIsARun) {
    EXPECT_EQ(problem("a person walks forward", carried({0.0, 0.0, 1.0})), "");
    EXPECT_EQ(problem("a person runs forward", carried({0.0, 0.0, 1.0})), "it runs, but the body walks");
    EXPECT_EQ(problem("a person walks forward", carried({0.0, 0.0, 3.0})), "it walks, but the body runs");
    EXPECT_EQ(problem("a person walks", carried({})), "it walks, but the body stays in place");
    EXPECT_EQ(problem("a person walks in place", carried({})), "");
}

TEST_F(CaptionDisagreementTest, AWayTheBodyDoesNotGo) {
    const MotionClip backward = carried({0.0, 0.0, -1.0});
    EXPECT_EQ(problem("a person walks backwards", backward), "");
    EXPECT_EQ(problem("a person walks forwards", backward), "it goes forwards, but the body does not");
    EXPECT_EQ(
        problem("a person walks backwards", carried({0.0, 0.0, 1.0})), "it goes backwards, but the body does not");
    const MotionClip sideways = carried({1.0, 0.0, 0.0});
    EXPECT_EQ(problem("walk to the left", sideways), "");
    EXPECT_EQ(problem("walk to the right", sideways), "it goes to the right, but the body does not");
}

TEST_F(CaptionDisagreementTest, WordsThatAreNotAboutWhereTheBodyGoesDoNotCount) {
    const MotionClip still = carried({});
    EXPECT_EQ(problem("a person leans forward and looks to the right", still), "");
    EXPECT_EQ(problem("a person stands, moving both hands forwards", still), "");
    EXPECT_EQ(problem("the head moves forward", still), "");
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
