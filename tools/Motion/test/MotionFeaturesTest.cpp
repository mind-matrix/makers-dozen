#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numbers>
#include <string>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/MotionFeatures.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::Vec3d;
using Test::aboutX;
using Test::aboutY;
using Test::expectNear;

class MotionFeaturesTest : public Test::ClipFixture {
protected:
    /// Ten frames of a body turning left at 1 rad/s while it walks forward at 1.5 m/s, bobbing and swinging its left
    /// thigh, with its left heel down on the first half.
    [[nodiscard]] MotionClip turningWalk() const {
        MotionClip clip = restClip(10);
        const double dt = clip.m_frameSeconds;
        Vec3d position = m_canonical.m_rest[0].translation;
        for (std::size_t frame = 0; frame < 10; ++frame) {
            const double angle = static_cast<double>(frame) * dt;
            if (frame > 0) {
                position = position + aboutY(angle - dt) * Vec3d{0.0, 0.0, 1.5 * dt};
            }
            clip.m_rootPositions[frame] = position + Vec3d{0.0, 0.02 * std::sin(static_cast<double>(frame)), 0.0};
            rotation(clip, frame, "root") = aboutY(angle) * rotation(clip, frame, "root");
            rotation(clip, frame, "upperleg01.L") =
                aboutX(0.1 * static_cast<double>(frame)) * rotation(clip, frame, "upperleg01.L");
            clip.m_contacts.push_back({frame < 5, false, false, false});
        }
        return clip;
    }

    /// `clip` turned by `radians` about the vertical axis through the origin and moved by `offset`.
    [[nodiscard]] static MotionClip moved(MotionClip clip, double radians, const Vec3d& offset) {
        const std::size_t bones = clip.m_skeleton.m_names.size();
        for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
            clip.m_rootPositions[frame] = aboutY(radians) * clip.m_rootPositions[frame] + offset;
            clip.m_rotations[frame * bones] = aboutY(radians) * clip.m_rotations[frame * bones];
        }
        return clip;
    }
};

TEST_F(MotionFeaturesTest, AFrameOfTheDatasetSkeletonHolds170Values) {
    EXPECT_EQ(m_canonical.m_names.size(), 27u);
    EXPECT_EQ(featureCount(m_canonical.m_names.size()), 170u);
    const MotionFeatures features = clipFeatures(turningWalk());
    EXPECT_EQ(features.m_frames, 10u);
    EXPECT_EQ(features.m_width, 170u);
    EXPECT_EQ(features.m_values.size(), 1700u);
}

TEST_F(MotionFeaturesTest, RatesAreMeasuredInTheRootsOwnHeading) {
    const MotionFeatures features = clipFeatures(turningWalk());
    for (std::size_t frame = 0; frame < features.m_frames; ++frame) {
        const float* row = features.m_values.data() + frame * features.m_width;
        EXPECT_NEAR(row[FeatureLayout::YAW_RATE], 1.0f, 1e-4f) << frame;
        EXPECT_NEAR(row[FeatureLayout::VELOCITY_X], 0.0f, 1e-4f) << frame;
        EXPECT_NEAR(row[FeatureLayout::VELOCITY_Z], 1.5f, 1e-4f) << frame;
    }
    const float* last = features.m_values.data() + 9 * features.m_width;
    EXPECT_EQ(last[featureCount(27) - 4], 0.0f);
    EXPECT_EQ(features.m_values[featureCount(27) - 4], 1.0f);
}

TEST_F(MotionFeaturesTest, FeaturesStayTheSameWhereverTheClipIsTurnedOrMoved) {
    const MotionClip clip = turningWalk();
    const MotionFeatures a = clipFeatures(clip);
    const MotionFeatures b = clipFeatures(moved(clip, 2.5, Vec3d{3.0, 0.0, -4.0}));
    ASSERT_EQ(a.m_values.size(), b.m_values.size());
    for (std::size_t i = 0; i < a.m_values.size(); ++i) {
        EXPECT_NEAR(a.m_values[i], b.m_values[i], 1e-4f) << i;
    }
}

TEST_F(MotionFeaturesTest, TheClipComesBackFromItsFeatures) {
    const MotionClip clip = moved(turningWalk(), -1.0, Vec3d{0.5, 0.0, 2.0});
    const auto rebuilt = clipFromFeatures(
        clipFeatures(clip),
        m_canonical,
        clip.m_frameSeconds,
        rootHeading(clip, 0),
        clip.m_rootPositions[0].x,
        clip.m_rootPositions[0].z);
    ASSERT_TRUE(rebuilt) << rebuilt.error().m_message;
    ASSERT_EQ(frameCount(rebuilt.value()), 10u);
    for (std::size_t frame = 0; frame < 10; ++frame) {
        SCOPED_TRACE(frame);
        expectNear(rebuilt.value().m_rootPositions[frame], clip.m_rootPositions[frame], 1e-4);
        const auto original = clipWorldPose(clip, frame);
        const auto again = clipWorldPose(rebuilt.value(), frame);
        for (std::size_t bone = 0; bone < original.size(); ++bone) {
            expectNear(again[bone].translation, original[bone].translation, 1e-4);
        }
        EXPECT_EQ(rebuilt.value().m_contacts[frame], clip.m_contacts[frame]);
    }
}

TEST_F(MotionFeaturesTest, RefusesFeaturesOfAnotherWidth) {
    MotionFeatures features = clipFeatures(turningWalk());
    features.m_width -= 1;
    EXPECT_FALSE(clipFromFeatures(features, m_canonical, DATASET_FRAME_SECONDS));
}

/// Clips in world axes and the 252 values a frame of them holds.
class WorldFeaturesTest : public MotionFeaturesTest {
protected:
    /// `frames` frames of the rest pose turned to `heading`, whose pelvis then pitches forward (about its own left) by
    /// `pitch` radians at each frame.
    template <typename Pitch>
    [[nodiscard]] MotionClip pitching(std::size_t frames, double heading, Pitch pitch) const {
        MotionClip clip = restClip(frames);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            rotation(clip, frame, "root") = aboutY(heading) * aboutX(pitch(frame)) * m_canonical.m_rest[0].rotation;
        }
        return clip;
    }

    [[nodiscard]] static float value(const MotionFeatures& features, std::size_t frame, std::size_t index) {
        return features.m_values[frame * features.m_width + index];
    }
};

TEST_F(WorldFeaturesTest, AStandingFrameHoldsItsPlaceHeadingBonesAndContactsInWorldAxes) {
    MotionClip clip = moved(restClip(1), 0.5, Vec3d{3.0, 0.0, -4.0});
    clip.m_contacts = {{true, false, false, true}};
    const MotionFeatures features = worldFeatures(clip);
    ASSERT_EQ(features.m_frames, 1u);
    ASSERT_EQ(features.m_width, 252u);
    ASSERT_EQ(features.m_values.size(), 252u);
    EXPECT_NEAR(value(features, 0, 0), 0.0f, 1e-6f);
    EXPECT_NEAR(value(features, 0, 1), m_rest[0].translation.y, 1e-6);
    EXPECT_NEAR(value(features, 0, 2), 0.0f, 1e-6f);
    EXPECT_NEAR(value(features, 0, 3), 0.8775826, 1e-6);
    EXPECT_NEAR(value(features, 0, 4), 0.4794255, 1e-6);
    const std::size_t wrist = bone("wrist.L");
    const Vec3d fromRoot = aboutY(0.5) * (m_rest[wrist].translation - m_rest[0].translation);
    EXPECT_NEAR(value(features, 0, 5 + 3 * wrist), fromRoot.x, 1e-6);
    EXPECT_NEAR(value(features, 0, 5 + 3 * wrist + 1), m_rest[wrist].translation.y, 1e-6);
    EXPECT_NEAR(value(features, 0, 5 + 3 * wrist + 2), fromRoot.z, 1e-6);
    const Mat3d turned = aboutY(0.5) * m_rest[wrist].rotation;
    for (std::size_t column = 0; column < 2; ++column) {
        for (std::size_t row = 0; row < 3; ++row) {
            EXPECT_NEAR(value(features, 0, 86 + 6 * wrist + 3 * column + row), turned.m[row][column], 1e-6);
        }
    }
    EXPECT_EQ(value(features, 0, 248), 1.0f);
    EXPECT_EQ(value(features, 0, 249), 0.0f);
    EXPECT_EQ(value(features, 0, 250), 0.0f);
    EXPECT_EQ(value(features, 0, 251), 1.0f);
}

TEST_F(WorldFeaturesTest, TheSmoothedRootLosesTheSwayOfEachStepAndThePelvisKeepsIt) {
    MotionClip clip = restClip(241);
    for (std::size_t frame = 0; frame < 241; ++frame) {
        const double time = static_cast<double>(frame) * clip.m_frameSeconds;
        clip.m_rootPositions[frame].x += 0.05 * std::sin(2.0 * std::numbers::pi * time);
        clip.m_rootPositions[frame].z += 1.2 * time;
    }
    const MotionFeatures features = worldFeatures(clip);
    // A Gaussian of 0.3 s leaves exp(-(2 pi 0.3)^2 / 2) = 0.169 of a sway with a period of one second.
    const std::size_t crest = 120 + 7;
    const double sway = 0.05 * std::sin(2.0 * std::numbers::pi * 7.0 / 30.0);
    const double start = value(features, 0, 0);
    ASSERT_EQ(start, 0.0);
    const double middle = value(features, 120, 0);
    EXPECT_NEAR(value(features, crest, 0) - middle, 0.169 * sway, 0.001);
    EXPECT_NEAR(value(features, crest, 5) - value(features, 120, 5), (1.0 - 0.169) * sway, 0.001);
    EXPECT_NEAR(value(features, crest, 2) - value(features, 120, 2), 1.2 * 7.0 / 30.0, 1e-5);
}

TEST_F(WorldFeaturesTest, TheClipComesBackFromItsFeaturesHoweverItIsTurnedAndMoved) {
    const MotionClip original = turningWalk();
    for (const double radians : {0.0, 2.5, -1.0}) {
        SCOPED_TRACE(radians);
        const MotionClip clip = moved(original, radians, Vec3d{3.0, 0.0, -4.0});
        const auto rebuilt = clipFromWorldFeatures(worldFeatures(clip), m_canonical, clip.m_frameSeconds);
        ASSERT_TRUE(rebuilt) << rebuilt.error().m_message;
        ASSERT_EQ(frameCount(rebuilt.value()), 10u);
        const std::vector<Vec3d> smoothed = smoothRootPath(clip.m_rootPositions, clip.m_frameSeconds);
        const Vec3d start{smoothed[0].x, 0.0, smoothed[0].z};
        for (std::size_t frame = 0; frame < 10; ++frame) {
            SCOPED_TRACE(frame);
            const auto pose = clipWorldPose(clip, frame);
            const auto again = clipWorldPose(rebuilt.value(), frame);
            for (std::size_t bone = 0; bone < pose.size(); ++bone) {
                expectNear(again[bone].translation, pose[bone].translation - start, 1e-5);
            }
            const auto rotations = frameRotations(rebuilt.value(), frame);
            const auto unturned = frameRotations(original, frame);
            for (std::size_t bone = 1; bone < pose.size(); ++bone) {
                EXPECT_LT(rotationAngle(Common::transpose(unturned[bone]) * rotations[bone]), 1e-3) << bone;
            }
            EXPECT_EQ(rebuilt.value().m_contacts[frame], clip.m_contacts[frame]);
        }
    }
}

TEST_F(WorldFeaturesTest, TheHeadingHoldsWhileTheBodyGetsUpFromItsFront) {
    // The pelvis goes from ten degrees past face down to upright, which turns its forward axis through the vertical.
    const MotionClip clip = pitching(56, 2.0, [](std::size_t frame) {
        return (100.0 - 2.0 * static_cast<double>(std::min<std::size_t>(frame, 50))) * std::numbers::pi / 180.0;
    });
    const MotionFeatures features = worldFeatures(clip);
    for (std::size_t frame = 0; frame < 56; ++frame) {
        EXPECT_NEAR(rootHeading(clip, frame), 2.0, 1e-9) << frame;
        EXPECT_NEAR(value(features, frame, 3), std::cos(2.0), 1e-6) << frame;
        EXPECT_NEAR(value(features, frame, 4), std::sin(2.0), 1e-6) << frame;
    }
}

TEST_F(WorldFeaturesTest, ALyingFrameTakesTheHeadingOfTheNearestUprightFrame) {
    MotionClip clip = pitching(7, 0.4, [](std::size_t frame) { return frame > 1 && frame < 5 ? 1.5 : 0.0; });
    for (std::size_t frame = 5; frame < 7; ++frame) {
        rotation(clip, frame, "root") = aboutY(1.0) * m_canonical.m_rest[0].rotation;
    }
    const std::array<double, 7> expected = {0.4, 0.4, 0.4, 0.4, 1.0, 1.0, 1.0};
    for (std::size_t frame = 0; frame < 7; ++frame) {
        EXPECT_NEAR(rootHeading(clip, frame), expected[frame], 1e-9) << frame;
    }
}

TEST_F(WorldFeaturesTest, ABodyThatOnlyLiesFacesWhereItWouldFaceStanding) {
    for (const double pitch : {1.45, -1.7}) {
        const MotionClip clip = pitching(3, -0.7, [&](std::size_t) { return pitch; });
        for (std::size_t frame = 0; frame < 3; ++frame) {
            EXPECT_NEAR(rootHeading(clip, frame), -0.7, 1e-9) << pitch;
        }
    }
}

TEST_F(WorldFeaturesTest, RefusesFeaturesOfAnotherLayout) {
    const auto rebuilt = clipFromWorldFeatures(clipFeatures(turningWalk()), m_canonical, DATASET_FRAME_SECONDS);
    ASSERT_FALSE(rebuilt);
    EXPECT_EQ(rebuilt.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

TEST(NpyTest, WritesAFloat32ArrayNumPyReads) {
    const MotionFeatures features{.m_frames = 2, .m_width = 3, .m_values = {1.0f, -2.0f, 0.5f, 3.0f, 4.0f, 5.0f}};
    const std::vector<std::byte> bytes = writeNpy(features);
    ASSERT_GE(bytes.size(), 10u);
    EXPECT_EQ(std::memcmp(bytes.data(), "\x93NUMPY\x01\x00", 8), 0);
    const std::size_t headerLength = static_cast<std::size_t>(bytes[8]) | (static_cast<std::size_t>(bytes[9]) << 8);
    const std::size_t dataStart = 10 + headerLength;
    EXPECT_EQ(dataStart % 64, 0u);
    const std::string header(reinterpret_cast<const char*>(bytes.data() + 10), headerLength);
    EXPECT_NE(header.find("'descr': '<f4'"), std::string::npos);
    EXPECT_NE(header.find("'shape': (2, 3)"), std::string::npos);
    EXPECT_EQ(header.back(), '\n');
    ASSERT_EQ(bytes.size(), dataStart + 6 * sizeof(float));
    const std::byte minusTwo[4] = {std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0xC0}};
    EXPECT_EQ(std::memcmp(bytes.data() + dataStart + 4, minusTwo, 4), 0);
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
