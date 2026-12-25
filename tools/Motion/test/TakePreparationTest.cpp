#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/TakePreparation.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::RigidTransform;
using Common::Vec3d;

constexpr double SOURCE_FRAME_SECONDS = 1.0 / 120.0;

/// A glTF point in the test source's axes (Z up, -Y forward) and centimetres.
Vec3d toSource(const Vec3d& gltf) {
    return Vec3d{gltf.x, -gltf.z, gltf.y} * 100.0;
}

/// The canonical skeleton written as a Z-up, centimetre source, and takes of it that stand still for a second, walk
/// forward at 1 m/s swinging their legs, then stand still again.
class TakePreparationTest : public Test::ClipFixture {
protected:
    void SetUp() override {
        ClipFixture::SetUp();
        std::string bones;
        for (std::size_t bone = 0; bone < m_canonical.m_names.size(); ++bone) {
            const std::int32_t parent = m_canonical.m_parents[bone];
            const Vec3d parentPosition = parent < 0 ? Vec3d{} : m_rest[static_cast<std::size_t>(parent)].translation;
            m_skeleton.m_names.push_back("src_" + m_canonical.m_names[bone]);
            m_skeleton.m_parents.push_back(parent);
            m_skeleton.m_offsets.push_back(toSource(m_rest[bone].translation - parentPosition));
            bones += (bone == 0 ? "" : ", ") +
                     ("\"" + m_canonical.m_names[bone] + "\": \"src_" + m_canonical.m_names[bone] + "\"");
        }
        auto source = parseMotionSource(
            R"({"formatVersion": 1, "id": "test", "licence": "CC0-1.0", "format": "bvh", "metresPerUnit": 0.01,
                "up": "+z", "forward": "-y", "bones": {)" +
            bones + "}}");
        ASSERT_TRUE(source) << source.error().m_message;
        m_source = std::move(source).value();
    }

    /// Stands for `stillSeconds`, walks for `walkSeconds`, then stands again; `jump` moves the root that far forward,
    /// in metres, between two frames halfway through the walk.
    [[nodiscard]] MotionTake walk(double stillSeconds, double walkSeconds, double jump = 0.0) const {
        MotionTake take{m_skeleton, SOURCE_FRAME_SECONDS, {}};
        const auto frames = static_cast<std::size_t>((2.0 * stillSeconds + walkSeconds) / SOURCE_FRAME_SECONDS);
        const std::size_t left = index("src_upperleg01.L");
        const std::size_t right = index("src_upperleg01.R");
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const double time = static_cast<double>(frame) * SOURCE_FRAME_SECONDS;
            const double walking = std::clamp(time - stillSeconds, 0.0, walkSeconds);
            const bool moving = time > stillSeconds && time < stillSeconds + walkSeconds;
            const double swing = moving ? 0.4 * std::sin(2.0 * std::numbers::pi * walking) : 0.0;
            const double forward = walking + (walking > walkSeconds / 2.0 ? jump : 0.0);
            for (std::size_t joint = 0; joint < m_skeleton.m_names.size(); ++joint) {
                Mat3d rotation;
                if (joint == left) {
                    rotation = axisAngle({1.0, 0.0, 0.0}, swing);
                } else if (joint == right) {
                    rotation = axisAngle({1.0, 0.0, 0.0}, -swing);
                }
                const Vec3d move = joint == 0 ? toSource(Vec3d{0.0, 0.0, forward}) : Vec3d{};
                take.m_poses.push_back(RigidTransform{rotation, m_skeleton.m_offsets[joint] + move});
            }
        }
        return take;
    }

    /// Stands for a second, waves the left arm for `waveSeconds` with both feet still, standing `sink` metres below
    /// the ground, then stands again.
    [[nodiscard]] MotionTake wave(double waveSeconds, double sink) const {
        MotionTake take{m_skeleton, SOURCE_FRAME_SECONDS, {}};
        const auto frames = static_cast<std::size_t>((2.0 + waveSeconds) / SOURCE_FRAME_SECONDS);
        const std::size_t arm = index("src_upperarm01.L");
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const double time = static_cast<double>(frame) * SOURCE_FRAME_SECONDS;
            const bool waving = time > 1.0 && time < 1.0 + waveSeconds;
            for (std::size_t joint = 0; joint < m_skeleton.m_names.size(); ++joint) {
                Mat3d rotation;
                if (joint == arm && waving) {
                    rotation = axisAngle({0.0, 1.0, 0.0}, 1.0 + 0.3 * std::sin(4.0 * time));
                }
                const Vec3d move = joint == 0 ? toSource(Vec3d{0.0, -sink, 0.0}) : Vec3d{};
                take.m_poses.push_back(RigidTransform{rotation, m_skeleton.m_offsets[joint] + move});
            }
        }
        return take;
    }

    /// Waves the left arm for four seconds while the whole body glides forward at 0.6 m/s, until it stops dead at
    /// source frame `landing`.
    [[nodiscard]] MotionTake glideAndStop(std::size_t landing) const {
        MotionTake take = wave(4.0, 0.0);
        const std::size_t joints = m_skeleton.m_names.size();
        const std::size_t arm = index("src_upperarm01.L");
        for (std::size_t frame = 0; frame < frameCount(take); ++frame) {
            const double glided = 0.6 * static_cast<double>(std::min(frame, landing)) * SOURCE_FRAME_SECONDS;
            RigidTransform& root = take.m_poses[frame * joints];
            root.translation = root.translation + toSource(Vec3d{0.0, 0.0, glided});
            take.m_poses[frame * joints + arm].rotation = axisAngle({0.0, 1.0, 0.0}, 1.0);
        }
        return take;
    }

    [[nodiscard]] std::size_t index(std::string_view name) const {
        return findJoint(m_skeleton, name).value_or(0);
    }

    SourceSkeleton m_skeleton;
    MotionSource m_source;
};

TEST_F(TakePreparationTest, CutsAWalkIntoSegmentsAndTheirMirrorImages) {
    const auto prepared = prepareTake(walk(1.0, 6.0), m_source, m_canonical, "walk");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    EXPECT_FALSE(prepared.value().m_dropped.has_value());
    const auto& segments = prepared.value().m_segments;
    ASSERT_GE(segments.size(), 2u);
    ASSERT_EQ(segments.size() % 2, 0u);
    std::size_t frames = 0;
    for (std::size_t i = 0; i < segments.size(); i += 2) {
        const MotionClip& segment = segments[i];
        const MotionClip& mirror = segments[i + 1];
        EXPECT_EQ(segment.m_name, "walk_" + std::to_string(i / 2));
        EXPECT_EQ(mirror.m_name, segment.m_name + "_mirror");
        EXPECT_FALSE(segment.m_mirrored);
        EXPECT_TRUE(mirror.m_mirrored);
        EXPECT_DOUBLE_EQ(segment.m_frameSeconds, DATASET_FRAME_SECONDS);
        EXPECT_EQ(segment.m_provenance.m_licence, "CC0-1.0");
        EXPECT_GE(static_cast<double>(frameCount(segment) - 1) * DATASET_FRAME_SECONDS, 2.0 - 1e-9);
        EXPECT_EQ(segment.m_contacts.size(), frameCount(segment));
        frames += frameCount(segment);
    }
    // The calibration stands at either end, and the half second after and before them, are cut.
    EXPECT_LE(static_cast<double>(frames) * DATASET_FRAME_SECONDS, 6.0 - 1.0 + 1e-9);
}

TEST_F(TakePreparationTest, StandsTheTakeOnTheGroundAndFindsFootContacts) {
    const auto prepared = prepareTake(wave(4.0, 0.03), m_source, m_canonical, "wave");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    EXPECT_NEAR(prepared.value().m_lift, 0.03, 1e-6);
    ASSERT_FALSE(prepared.value().m_segments.empty());
    for (const MotionClip& segment : prepared.value().m_segments) {
        for (const auto& contacts : segment.m_contacts) {
            EXPECT_TRUE(std::ranges::all_of(contacts, [](bool contact) { return contact; }));
        }
    }
}

TEST_F(TakePreparationTest, FeetThatSlideWithTheBodyAreNotContacts) {
    const auto prepared = prepareTake(walk(1.0, 6.0), m_source, m_canonical, "walk");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    for (const MotionClip& segment : prepared.value().m_segments) {
        for (const auto& contacts : segment.m_contacts) {
            EXPECT_TRUE(std::ranges::none_of(contacts, [](bool contact) { return contact; }));
        }
    }
}

TEST_F(TakePreparationTest, AFootLandsWithinHalfAFrameOfItsTrueTime) {
    for (std::size_t landing = 300; landing < 304; ++landing) {
        SCOPED_TRACE(landing);
        const auto prepared = prepareTake(glideAndStop(landing), m_source, m_canonical, "glide");
        ASSERT_TRUE(prepared) << prepared.error().m_message;
        ASSERT_EQ(prepared.value().m_segments.size(), 2u);
        const auto& contacts = prepared.value().m_segments[0].m_contacts;
        const auto first = std::ranges::find_if(contacts, [](const auto& points) { return points[0]; });
        const double seconds = static_cast<double>(first - contacts.begin()) / 30.0;
        EXPECT_NEAR(seconds, static_cast<double>(landing) * SOURCE_FRAME_SECONDS, 0.5 / 30.0 + 1e-9);
    }
}

TEST_F(TakePreparationTest, DropsATakeWithAMarkerGlitch) {
    const auto prepared = prepareTake(walk(1.0, 6.0, 0.5), m_source, m_canonical, "glitch");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    EXPECT_TRUE(prepared.value().m_dropped.has_value());
    EXPECT_TRUE(prepared.value().m_segments.empty());
}

TEST_F(TakePreparationTest, DropsATakeThatOnlyStandsInTheCalibrationPose) {
    const auto prepared = prepareTake(walk(2.0, 0.0), m_source, m_canonical, "still");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    EXPECT_TRUE(prepared.value().m_dropped.has_value());
}

TEST_F(TakePreparationTest, AWalkTooShortForASegmentGivesNone) {
    const auto prepared = prepareTake(walk(1.0, 2.5), m_source, m_canonical, "short");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    EXPECT_FALSE(prepared.value().m_dropped.has_value());
    EXPECT_TRUE(prepared.value().m_segments.empty());
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
