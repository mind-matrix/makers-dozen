#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/ClipFitting.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::RigidTransform;
using Common::Vec3d;
using Test::aboutX;
using Test::aboutY;
using Test::aboutZ;
using Test::expectNear;

/// The largest foot slide the plan allows on any body: a starting value.
constexpr double SLIDE_GATE = 0.01;

class ClipFittingTest : public Test::ClipFixture {
protected:
    [[nodiscard]] Character::Skeleton body(double height) const {
        Character::Phenotype phenotype;
        phenotype.m_height = height;
        auto skeleton = annySkeleton(*m_model, phenotype);
        EXPECT_TRUE(skeleton) << skeleton.error().m_message;
        return std::move(skeleton).value();
    }

    [[nodiscard]] static std::size_t index(const Character::Skeleton& skeleton, std::string_view name) {
        return static_cast<std::size_t>(std::ranges::find(skeleton.m_names, name) - skeleton.m_names.begin());
    }

    /// The canonical body squatting a little (thighs 0.5 rad forward, shins 0.5 rad back), its right foot flat and its
    /// left foot turned from flat by `leftFoot` in each frame.
    [[nodiscard]] MotionClip squat(const std::vector<Mat3d>& leftFoot) const {
        MotionClip clip = restClip(leftFoot.size());
        std::vector<Mat3d> world(m_canonical.m_names.size());
        for (std::size_t index = 0; index < world.size(); ++index) {
            world[index] = m_rest[index].rotation;
        }
        for (const std::string_view side : {".L", ".R"}) {
            world[bone("upperleg01" + std::string(side))] =
                aboutX(-0.5) * m_rest[bone("upperleg01" + std::string(side))].rotation;
            world[bone("lowerleg01" + std::string(side))] =
                aboutX(0.5) * m_rest[bone("lowerleg01" + std::string(side))].rotation;
        }
        for (std::size_t frame = 0; frame < leftFoot.size(); ++frame) {
            for (const std::string_view name : {"foot.L", "toe2-1.L"}) {
                world[bone(name)] = leftFoot[frame] * m_rest[bone(name)].rotation;
            }
            for (std::size_t index = 1; index < world.size(); ++index) {
                const auto parent = static_cast<std::size_t>(m_canonical.m_parents[index]);
                clip.m_rotations[frame * world.size() + index] = Common::transpose(world[parent]) * world[index];
            }
        }
        return clip;
    }

    /// The squatting body gliding 20 cm forward over a third of a second with its left foot on the ground throughout:
    /// unpinned, the left foot slides with the body.
    [[nodiscard]] MotionClip glide() const {
        MotionClip clip = squat(std::vector<Mat3d>(11, aboutX(0.0)));
        for (std::size_t frame = 0; frame < 11; ++frame) {
            clip.m_rootPositions[frame].z += -0.1 + 0.02 * static_cast<double>(frame);
        }
        clip.m_contacts.assign(11, {true, true, false, false});
        return clip;
    }

    /// The farthest `bone` of `skeleton` gets across the ground from its place at `first` until `last`.
    [[nodiscard]] static double wayOf(
        const FittedClip& clip,
        const Character::Skeleton& skeleton,
        std::string_view bone,
        std::size_t first,
        std::size_t last) {
        const Vec3d start = fittedWorldPose(clip, skeleton, first)[index(skeleton, bone)].translation;
        double farthest = 0.0;
        for (std::size_t frame = first; frame <= last; ++frame) {
            const Vec3d place = fittedWorldPose(clip, skeleton, frame)[index(skeleton, bone)].translation;
            farthest = std::max(farthest, std::hypot(place.x - start.x, place.z - start.z));
        }
        return farthest;
    }

    [[nodiscard]] double hipScale(const Character::Skeleton& skeleton) const {
        return skeleton.m_restPoses[0].translation.y / m_canonical.m_rest[0].translation.y;
    }
};

TEST_F(ClipFittingTest, TheRestClipGivesTheCharactersOwnRestPose) {
    const Character::Skeleton tall = body(1.0);
    const auto fitted = fitClip(restClip(2), tall);
    ASSERT_TRUE(fitted) << fitted.error().m_message;
    EXPECT_EQ(frameCount(fitted.value()), 2u);
    EXPECT_EQ(fitted.value().m_animatedBones.size(), m_canonical.m_names.size());
    const auto world = fittedWorldPose(fitted.value(), tall, 1);
    for (std::size_t bone = 0; bone < world.size(); ++bone) {
        SCOPED_TRACE(tall.m_names[bone]);
        expectNear(world[bone].translation, tall.m_restPoses[bone].translation);
    }
}

TEST_F(ClipFittingTest, BonesTurnFromTheirOwnRestAsTheCanonicalBonesDo) {
    MotionClip clip = restClip(1);
    const std::size_t knee = bone("lowerleg01.L");
    const std::size_t thigh = static_cast<std::size_t>(m_canonical.m_parents[knee]);
    const Mat3d turn = aboutY(0.5) * aboutZ(0.3);
    clip.m_rotations[knee] = Common::transpose(m_rest[thigh].rotation) * turn * m_rest[knee].rotation;
    const Character::Skeleton tall = body(1.0);
    const auto fitted = fitClip(clip, tall);
    ASSERT_TRUE(fitted) << fitted.error().m_message;
    const auto world = fittedWorldPose(fitted.value(), tall, 0);
    const auto& rest = tall.m_restPoses;
    const std::size_t tallKnee = index(tall, "lowerleg01.L");
    const std::size_t tallFoot = index(tall, "foot.L");
    expectNear(
        world[tallFoot].translation,
        rest[tallKnee].translation + turn * (rest[tallFoot].translation - rest[tallKnee].translation));
}

TEST_F(ClipFittingTest, TheRootsPathScalesWithTheHipHeight) {
    MotionClip clip = restClip(2);
    clip.m_rootPositions[1].z += 0.3;
    const Character::Skeleton tall = body(1.0);
    const auto fitted = fitClip(clip, tall);
    ASSERT_TRUE(fitted);
    const Vec3d step = fittedWorldPose(fitted.value(), tall, 1)[0].translation -
                       fittedWorldPose(fitted.value(), tall, 0)[0].translation;
    expectNear(step, Vec3d{0.0, 0.0, 0.3 * hipScale(tall)});
    EXPECT_GT(hipScale(tall), 1.0);
}

TEST_F(ClipFittingTest, PinnedFeetHoldStillOnShortAndTallBodies) {
    for (const double height : {0.0, 1.0}) {
        SCOPED_TRACE(height);
        const Character::Skeleton skeleton = body(height);
        const auto loose = fitClip(glide(), skeleton, FitOptions{.m_pinFeet = false});
        const auto pinned = fitClip(glide(), skeleton);
        ASSERT_TRUE(loose);
        ASSERT_TRUE(pinned);
        EXPECT_GT(measureFootSlide(loose.value(), skeleton).m_maximumDrift, 0.15 * hipScale(skeleton));
        const FootSlide slide = measureFootSlide(pinned.value(), skeleton);
        EXPECT_LT(slide.m_maximumDrift, SLIDE_GATE);
        EXPECT_EQ(slide.m_contactFrames, 22u);
        const std::size_t leftFoot = index(skeleton, "foot.L");
        const std::size_t rightFoot = index(skeleton, "foot.R");
        const Vec3d landing = fittedWorldPose(pinned.value(), skeleton, 0)[leftFoot].translation;
        for (std::size_t frame = 0; frame < 11; ++frame) {
            const auto before = fittedWorldPose(loose.value(), skeleton, frame);
            const auto after = fittedWorldPose(pinned.value(), skeleton, frame);
            expectNear(after[leftFoot].translation, landing, 1e-6);
            expectNear(after[rightFoot].translation, before[rightFoot].translation);
            const Mat3d footTurn = Common::transpose(before[leftFoot].rotation) * after[leftFoot].rotation;
            EXPECT_NEAR(rotationAngle(footTurn), 0.0, 1e-9) << "the pinned foot keeps its orientation";
        }
    }
}

TEST_F(ClipFittingTest, AFlatFootThatTwistsStaysInOnePlaceFromHeelToToe) {
    std::vector<Mat3d> twist;
    for (std::size_t frame = 0; frame < 11; ++frame) {
        twist.push_back(aboutY(0.04 * static_cast<double>(frame)));
    }
    MotionClip clip = squat(twist);
    clip.m_contacts.assign(11, {true, true, false, false});
    for (const double height : {0.0, 1.0}) {
        SCOPED_TRACE(height);
        const Character::Skeleton skeleton = body(height);
        const auto loose = fitClip(clip, skeleton, FitOptions{.m_pinFeet = false});
        const auto pinned = fitClip(clip, skeleton);
        ASSERT_TRUE(loose);
        ASSERT_TRUE(pinned);
        EXPECT_GT(wayOf(loose.value(), skeleton, "toe2-1.L", 0, 10), 0.03);
        EXPECT_LT(wayOf(pinned.value(), skeleton, "toe2-1.L", 0, 10), 1e-6);
        EXPECT_LT(wayOf(pinned.value(), skeleton, "foot.L", 0, 10), 1e-6);
        const std::size_t foot = index(skeleton, "foot.L");
        const auto middle = fittedWorldPose(loose.value(), skeleton, 5)[foot].rotation;
        for (const std::size_t frame : {0u, 10u}) {
            const auto held = fittedWorldPose(pinned.value(), skeleton, frame)[foot].rotation;
            EXPECT_NEAR(rotationAngle(Common::transpose(middle) * held), 0.0, 1e-6) << "the mean direction";
        }
    }
}

TEST_F(ClipFittingTest, AFootThatRollsStaysWhereItStoodOnThePartThatTouches) {
    for (const bool forwards : {true, false}) {
        SCOPED_TRACE(forwards ? "from heel to toe" : "from toe to heel");
        std::vector<Mat3d> roll;
        std::vector<std::array<bool, FOOT_POINT_COUNT>> contacts;
        for (std::size_t frame = 0; frame < 15; ++frame) {
            const std::size_t step = forwards ? frame : 14 - frame;
            const double lift = 0.08 * (static_cast<double>(step) - 7.0);
            roll.push_back(aboutX(std::abs(lift) < 0.2 ? 0.0 : lift));
            contacts.push_back({step < 10, step >= 5, false, false});
        }
        MotionClip clip = squat(roll);
        clip.m_contacts = contacts;
        for (std::size_t frame = 0; frame < 15; ++frame) {
            clip.m_rootPositions[frame].z += 0.01 * static_cast<double>(frame);
        }
        const std::size_t heelFirst = forwards ? 0 : 5;
        const std::size_t toeFirst = forwards ? 5 : 0;
        for (const double height : {0.0, 1.0}) {
            SCOPED_TRACE(height);
            const Character::Skeleton skeleton = body(height);
            const auto fitted = fitClip(clip, skeleton);
            ASSERT_TRUE(fitted);
            EXPECT_LT(wayOf(fitted.value(), skeleton, "foot.L", heelFirst, heelFirst + 9), 1e-6);
            EXPECT_LT(wayOf(fitted.value(), skeleton, "toe2-1.L", toeFirst, toeFirst + 9), 1e-6);
            EXPECT_GT(wayOf(fitted.value(), skeleton, "foot.L", 0, 14), 0.01);
        }
    }
}

TEST_F(ClipFittingTest, TheLowerEndOfAFootLeadsWhileBothEndsTouch) {
    std::vector<Mat3d> rising;
    for (std::size_t frame = 0; frame < 11; ++frame) {
        rising.push_back(aboutX(0.04 * static_cast<double>(frame)));
    }
    MotionClip clip = squat(rising);
    clip.m_contacts.assign(11, {true, true, false, false});
    const Character::Skeleton skeleton = body(0.5);
    const auto fitted = fitClip(clip, skeleton);
    ASSERT_TRUE(fitted);
    const double heelWay = wayOf(fitted.value(), skeleton, "foot.L", 0, 10);
    EXPECT_GT(heelWay, 0.01) << "the ankle goes over the toe as the heel rises";
    EXPECT_LT(wayOf(fitted.value(), skeleton, "toe2-1.L", 0, 10), 0.2 * heelWay);
}

TEST_F(ClipFittingTest, AFootPlantedAcrossTheSeamOfALoopStaysInOnePlace) {
    const Character::Skeleton skeleton = body(0.8);
    MotionClip clip = glide();
    clip.m_contacts.assign(11, {false, false, false, false});
    for (const std::size_t frame : {0u, 1u, 2u, 8u, 9u, 10u}) {
        clip.m_contacts[frame] = {true, true, false, false};
    }
    const auto once = fitClip(clip, skeleton);
    const auto looped = fitClip(clip, skeleton, FitOptions{.m_loops = true});
    ASSERT_TRUE(once);
    ASSERT_TRUE(looped);
    EXPECT_FALSE(once.value().m_loops);
    EXPECT_TRUE(looped.value().m_loops);
    const FootSlide slide = measureFootSlide(looped.value(), skeleton);
    EXPECT_LT(slide.m_maximumDrift, 1e-6);
    EXPECT_EQ(slide.m_contactFrames, 10u) << "one contact of five frames for the heel and one for the toe";
    FittedClip played = once.value();
    played.m_loops = true;
    EXPECT_NEAR(measureFootSlide(played, skeleton).m_maximumDrift, 0.04 * hipScale(skeleton), 1e-6)
        << "pinned on each side of the seam alone, the foot jumps by the two frames between the pins";

    const std::size_t foot = index(skeleton, "foot.L");
    const auto first = fittedWorldPose(looped.value(), skeleton, 0);
    const auto last = fittedWorldPose(looped.value(), skeleton, 10);
    expectNear(last[foot].translation - last[0].translation, first[foot].translation - first[0].translation, 1e-6);
}

TEST_F(ClipFittingTest, APinFadesAcrossTheSeamOfALoop) {
    const Character::Skeleton skeleton = body(0.5);
    MotionClip clip = glide();
    clip.m_contacts.assign(11, {false, false, false, false});
    for (std::size_t frame = 0; frame < 8; ++frame) {
        clip.m_contacts[frame] = {true, true, false, false};
    }
    const std::size_t foot = index(skeleton, "foot.L");
    const auto shift = [&](bool loops, std::size_t frame) {
        const auto loose = fitClip(clip, skeleton, FitOptions{.m_pinFeet = false});
        const auto pinned = fitClip(clip, skeleton, FitOptions{.m_loops = loops});
        EXPECT_TRUE(loose);
        EXPECT_TRUE(pinned);
        return Common::length(
            fittedWorldPose(pinned.value(), skeleton, frame)[foot].translation -
            fittedWorldPose(loose.value(), skeleton, frame)[foot].translation);
    };
    EXPECT_NEAR(shift(false, 10), 0.0, 1e-9);
    EXPECT_NEAR(shift(true, 10), shift(true, 0), 1e-6) << "the last frame is the first of the next pass";
    EXPECT_NEAR(shift(true, 9), shift(true, 0) * 2.0 / 3.0, 1e-6);
}

TEST_F(ClipFittingTest, APinFadesOutOverTheRampAfterTheFootLifts) {
    const Character::Skeleton skeleton = body(0.5);
    MotionClip clip = glide();
    for (std::size_t frame = 5; frame < 11; ++frame) {
        clip.m_contacts[frame] = {false, false, false, false};
    }
    const auto loose = fitClip(clip, skeleton, FitOptions{.m_pinFeet = false});
    const auto pinned = fitClip(clip, skeleton);
    ASSERT_TRUE(loose);
    ASSERT_TRUE(pinned);
    const std::size_t foot = index(skeleton, "foot.L");
    const auto gap = [&](std::size_t frame) {
        return Common::length(
            fittedWorldPose(pinned.value(), skeleton, frame)[foot].translation -
            fittedWorldPose(loose.value(), skeleton, frame)[foot].translation);
    };
    EXPECT_GT(gap(4), gap(5));
    EXPECT_GT(gap(5), gap(6));
    EXPECT_GT(gap(6), 0.0);
    EXPECT_NEAR(gap(7), 0.0, 1e-12) << "two frames after the lift the foot moves freely";
}

TEST_F(ClipFittingTest, FingersHoldTheHandPoseOfTheClip) {
    const Character::Skeleton skeleton = body(0.5);
    MotionClip clip = restClip(2);
    const auto open = fitClip(clip, skeleton);
    clip.m_hands = "loose fist";
    const auto closed = fitClip(clip, skeleton);
    ASSERT_TRUE(open);
    ASSERT_TRUE(closed) << closed.error().m_message;
    for (const char* side : {".L", ".R"}) {
        const std::size_t joint = index(skeleton, std::string("finger3-2") + side);
        const double turned = rotationAngle(
            Common::transpose(open.value().m_locals[joint].rotation) * closed.value().m_locals[joint].rotation);
        EXPECT_NEAR(turned * 180.0 / std::numbers::pi, 62.0, 1e-6);
        const auto placeOf = [&](const FittedClip& fitted, const std::string& name) {
            return fittedWorldPose(fitted, skeleton, 1)[index(skeleton, name + side)].translation;
        };
        const Vec3d thumb = placeOf(open.value(), "finger1-3");
        EXPECT_LT(
            Common::length(placeOf(closed.value(), "finger4-3") - thumb),
            Common::length(placeOf(open.value(), "finger4-3") - thumb) - 0.02);
        EXPECT_TRUE(std::ranges::binary_search(closed.value().m_animatedBones, static_cast<std::uint32_t>(joint)));
        EXPECT_FALSE(std::ranges::binary_search(open.value().m_animatedBones, static_cast<std::uint32_t>(joint)));
    }
}

TEST_F(ClipFittingTest, RefusesACharacterWithoutTheClipsBones) {
    Character::Skeleton skeleton = body(0.5);
    skeleton.m_names[index(skeleton, "toe2-1.L")] = "missing";
    const auto fitted = fitClip(restClip(1), skeleton);
    ASSERT_FALSE(fitted);
    EXPECT_EQ(fitted.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
