#include <gtest/gtest.h>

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
