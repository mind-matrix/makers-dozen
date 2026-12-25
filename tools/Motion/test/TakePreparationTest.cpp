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
        auto limits = canonicalLimits(*m_model);
        ASSERT_TRUE(limits) << limits.error().m_message;
        m_limits = std::move(limits).value();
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
            R"({"formatVersion": 2, "id": "test", "licence": "CC0-1.0", "terms": "release", "format": "bvh", "metresPerUnit": 0.01,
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
    ClipLimits m_limits;
};

TEST_F(TakePreparationTest, CutsAWalkIntoSegmentsAndTheirMirrorImages) {
    const auto prepared = prepareTake(walk(1.0, 6.0), m_source, m_canonical, m_limits, "walk");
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
        EXPECT_EQ(segment.m_provenance.m_terms, RELEASE_TERMS);
        EXPECT_GE(static_cast<double>(frameCount(segment) - 1) * DATASET_FRAME_SECONDS, 2.0 - 1e-9);
        EXPECT_EQ(segment.m_contacts.size(), frameCount(segment));
        frames += frameCount(segment);
    }
    // The calibration stands at either end, and the half second after and before them, are cut.
    EXPECT_LE(static_cast<double>(frames) * DATASET_FRAME_SECONDS, 6.0 - 1.0 + 1e-9);
}

TEST_F(TakePreparationTest, StandsTheTakeOnTheGroundAndFindsFootContacts) {
    const auto prepared = prepareTake(wave(4.0, 0.03), m_source, m_canonical, m_limits, "wave");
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
    const auto prepared = prepareTake(glideAndStop(1000), m_source, m_canonical, m_limits, "glide");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    ASSERT_FALSE(prepared.value().m_segments.empty());
    for (const MotionClip& segment : prepared.value().m_segments) {
        for (const auto& contacts : segment.m_contacts) {
            EXPECT_TRUE(std::ranges::none_of(contacts, [](bool contact) { return contact; }));
        }
    }
}

TEST_F(TakePreparationTest, AFootLandsWithinHalfAFrameOfItsTrueTime) {
    for (std::size_t landing = 300; landing < 304; ++landing) {
        SCOPED_TRACE(landing);
        const auto prepared = prepareTake(glideAndStop(landing), m_source, m_canonical, m_limits, "glide");
        ASSERT_TRUE(prepared) << prepared.error().m_message;
        ASSERT_EQ(prepared.value().m_segments.size(), 2u);
        const auto& contacts = prepared.value().m_segments[0].m_contacts;
        const auto first = std::ranges::find_if(contacts, [](const auto& points) { return points[0]; });
        const double seconds = static_cast<double>(first - contacts.begin()) / 30.0;
        EXPECT_NEAR(seconds, static_cast<double>(landing) * SOURCE_FRAME_SECONDS, 0.5 / 30.0 + 1e-9);
    }
}

TEST_F(TakePreparationTest, BringsJointsInsideTheirLimits) {
    MotionTake take = wave(5.0, 0.0);
    const std::size_t joints = m_skeleton.m_names.size();
    for (std::size_t frame = 0; frame < frameCount(take); ++frame) {
        take.m_poses[frame * joints + index("src_lowerarm01.R")].rotation = axisAngle({0.0, 0.0, 1.0}, 2.0);
        take.m_poses[frame * joints + index("src_neck01")].rotation = axisAngle({0.0, 0.0, 1.0}, 2.5);
    }
    const auto prepared = prepareTake(take, m_source, m_canonical, m_limits, "wave");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    ASSERT_FALSE(prepared.value().m_segments.empty());
    for (MotionClip segment : prepared.value().m_segments) {
        for (const JointCorrection& correction : limitJoints(segment, m_limits)) {
            EXPECT_LT(correction.m_angle, 0.01) << correction.m_bone;
        }
    }
}

TEST_F(TakePreparationTest, PartsATakeAtAMarkerGlitch) {
    // The root jumps half a metre three seconds into the walk.
    const auto prepared = prepareTake(walk(1.0, 6.0, 0.5), m_source, m_canonical, m_limits, "glitch");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    EXPECT_FALSE(prepared.value().m_dropped.has_value());
    ASSERT_EQ(prepared.value().m_segments.size(), 4u);
    for (const MotionClip& segment : prepared.value().m_segments) {
        EXPECT_TRUE(findGlitches(segment).empty());
        EXPECT_LT(frameCount(segment), 91u);
    }
}

TEST_F(TakePreparationTest, SaysWhatAGlitchIsWhenItLeavesNothingOfATake) {
    const auto prepared = prepareTake(walk(1.0, 2.5, 0.5), m_source, m_canonical, m_limits, "glitch");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    ASSERT_TRUE(prepared.value().m_dropped.has_value());
    EXPECT_NE(prepared.value().m_dropped->find("the root moves"), std::string::npos);
    EXPECT_TRUE(prepared.value().m_segments.empty());
}

TEST_F(TakePreparationTest, DropsATakeThatOnlyStandsInTheCalibrationPose) {
    const auto prepared = prepareTake(walk(2.0, 0.0), m_source, m_canonical, m_limits, "still");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    EXPECT_TRUE(prepared.value().m_dropped.has_value());
}

TEST_F(TakePreparationTest, AWalkTooShortForASegmentGivesNone) {
    const auto prepared = prepareTake(walk(1.0, 1.5), m_source, m_canonical, m_limits, "short");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    EXPECT_FALSE(prepared.value().m_dropped.has_value());
    EXPECT_TRUE(prepared.value().m_segments.empty());
}

/// The seconds `prepared` lost for `reason`.
double lostTo(const PreparedTake& prepared, std::string_view reason) {
    double seconds = 0.0;
    for (const LostTime& lost : prepared.m_lost) {
        seconds += lost.m_reason == reason ? lost.m_seconds : 0.0;
    }
    return seconds;
}

/// The seconds of `prepared`'s segments, without their mirror images.
double keptIn(const PreparedTake& prepared) {
    double seconds = 0.0;
    for (const MotionClip& segment : prepared.m_segments) {
        seconds += segment.m_mirrored ? 0.0 : static_cast<double>(frameCount(segment)) * segment.m_frameSeconds;
    }
    return seconds;
}

TEST_F(TakePreparationTest, KeepsOnlyTheStretchesTheSourceNames) {
    m_source.m_cuts["walk"] = {FrameRange{240, 479}, FrameRange{600, 839}};
    const auto prepared = prepareTake(walk(1.0, 6.0), m_source, m_canonical, m_limits, "walk");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    const auto& segments = prepared.value().m_segments;
    ASSERT_EQ(segments.size(), 4u);
    // Frame 240 is one second into the walk and frame 600 four, at 1 m/s.
    const Vec3d first = segments[0].m_rootPositions.front();
    const Vec3d second = segments[2].m_rootPositions.front();
    EXPECT_NEAR(second.z - first.z, 3.0, 1e-6);
    EXPECT_NEAR(keptIn(prepared.value()), 4.0, 0.05);
    EXPECT_NEAR(lostTo(prepared.value(), "outside the cuts"), 4.0, 1e-9);
}

TEST_F(TakePreparationTest, KeepsStandingInASourceWithoutCalibrationPoses) {
    m_source.m_calibrated = false;
    const auto prepared = prepareTake(walk(2.0, 0.0), m_source, m_canonical, m_limits, "still");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    EXPECT_NEAR(keptIn(prepared.value()), 4.0, 0.05);
}

TEST_F(TakePreparationTest, PlaysALoopOnEndAndCountsItOnce) {
    // One second of walking: the legs swing out and back once.
    MotionTake pass = walk(0.0, 4.0);
    pass.m_poses.resize(121 * m_skeleton.m_names.size());
    m_source.m_calibrated = false;
    m_source.m_loops = {"cycle"};
    const auto prepared = prepareTake(pass, m_source, m_canonical, m_limits, "cycle");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    EXPECT_NEAR(keptIn(prepared.value()), 6.0, 0.05);
    EXPECT_NEAR(prepared.value().m_readSeconds, 121.0 / 120.0, 1e-9);
    const MotionClip& segment = prepared.value().m_segments.at(0);
    EXPECT_NEAR(segment.m_rootPositions.back().z - segment.m_rootPositions.front().z, 6.0, 0.05);
}

TEST_F(TakePreparationTest, CountsWhatALoopLosesAsAPartOfOnePass) {
    MotionTake pass = walk(0.0, 4.0);
    pass.m_poses.resize(121 * m_skeleton.m_names.size());
    m_source.m_calibrated = false;
    m_source.m_loops = {"cycle"};
    m_source.m_cuts["cycle"] = {FrameRange{0, 359}};
    const auto prepared = prepareTake(pass, m_source, m_canonical, m_limits, "cycle");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    EXPECT_NEAR(lostTo(prepared.value(), "outside the cuts"), 0.5, 0.01);
}

TEST_F(TakePreparationTest, RefusesAStretchBeyondTheTake) {
    m_source.m_cuts["walk"] = {FrameRange{0, 5000}};
    const auto prepared = prepareTake(walk(1.0, 6.0), m_source, m_canonical, m_limits, "walk");
    ASSERT_FALSE(prepared);
    EXPECT_EQ(prepared.error().m_message.rfind("cuts.walk", 0), 0u) << prepared.error().m_message;
}

TEST_F(TakePreparationTest, AccountsForEverySecondItRead) {
    for (const MotionTake& take : {walk(1.0, 6.0), walk(1.0, 6.0, 0.5), walk(2.0, 0.0), walk(1.0, 2.5)}) {
        const auto prepared = prepareTake(take, m_source, m_canonical, m_limits, "take");
        ASSERT_TRUE(prepared) << prepared.error().m_message;
        EXPECT_NEAR(prepared.value().m_readSeconds, static_cast<double>(frameCount(take)) * SOURCE_FRAME_SECONDS, 1e-9);
        double lost = 0.0;
        for (const LostTime& time : prepared.value().m_lost) {
            lost += time.m_seconds;
        }
        // Each segment is cut at whole frames of the dataset.
        const double rounding = static_cast<double>(std::max<std::size_t>(prepared.value().m_segments.size() / 2, 1)) *
                                DATASET_FRAME_SECONDS;
        EXPECT_NEAR(keptIn(prepared.value()) + lost, prepared.value().m_readSeconds, rounding);
    }
}

TEST_F(TakePreparationTest, SaysWhatATakeLostItsTimeTo) {
    // At either end a second of standing, the time a leg takes to swing 0.35 rad, and the half second after it.
    const double calibration = 2.0 * (1.0 + std::asin(0.35 / 0.4) / (2.0 * std::numbers::pi) + 0.5);
    const auto glitched = prepareTake(walk(1.0, 6.0, 0.5), m_source, m_canonical, m_limits, "glitch");
    ASSERT_TRUE(glitched) << glitched.error().m_message;
    EXPECT_NEAR(lostTo(glitched.value(), "calibration pose"), calibration, 0.03);
    EXPECT_NEAR(lostTo(glitched.value(), "glitch"), 0.5, 0.03);
    const auto brief = prepareTake(walk(1.0, 1.5), m_source, m_canonical, m_limits, "short");
    ASSERT_TRUE(brief) << brief.error().m_message;
    EXPECT_NEAR(lostTo(brief.value(), "too short"), 3.5 - calibration, 0.03);
}

TEST_F(TakePreparationTest, RefusesATakeWhoseFeetPointBackwards) {
    MotionTake take = wave(4.0, 0.0);
    const std::size_t joints = m_skeleton.m_names.size();
    for (std::size_t frame = 0; frame < frameCount(take); ++frame) {
        for (const std::string_view foot : {"src_foot.L", "src_foot.R"}) {
            take.m_poses[frame * joints + index(foot)].rotation = axisAngle({0.0, 0.0, 1.0}, std::numbers::pi);
        }
    }
    m_source.m_cuts["wave"] = {FrameRange{130, 579}};
    const auto prepared = prepareTake(take, m_source, m_canonical, m_limits, "wave");
    ASSERT_TRUE(prepared) << prepared.error().m_message;
    EXPECT_TRUE(prepared.value().m_segments.empty());
    EXPECT_NEAR(lostTo(prepared.value(), "feet point backwards"), 3.75, 1e-6);
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
