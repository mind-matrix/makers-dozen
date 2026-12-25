#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <numbers>
#include <utility>

#include "../../Motion/test/ClipFixture.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/ClipLoop.h"
#include "MakersDozen/Tools/Motion/MotionFeatures.h"
#include "MakersDozen/Tools/MotionModel/MotionGenerator.h"
#include "MakersDozen/Tools/MotionModel/Sampling.h"
#include "TestData.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::Mat3d;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;
using Motion::MotionClip;
using Motion::MotionRequest;
using Motion::Test::aboutX;
using Motion::Test::expectNear;
using ::testing::Each;
using ::testing::HasSubstr;
using ::testing::SizeIs;
namespace Layout = Motion::WorldFeatureLayout;

/// The frames of one swing of the legs there and back.
constexpr std::size_t PERIOD = 36;
/// What the test's model takes from each feature, and what it then divides by.
constexpr float MEAN = 0.1F;
constexpr float SPREAD = 0.5F;

/// Reads every prompt as the same word.
class OneWordEncoder final : public TextEncoderInterface {
public:
    ToolResult<EncodedText> encode(std::string_view) override {
        return ToolResult<EncodedText>::success({.m_pieces = {1}, .m_vectors = {1.0F}, .m_width = 1, .m_left = m_left});
    }

    std::string m_left;
};

/// A network that sees one clip whatever it is given, a little changed by the noise it started from. Like the real one
/// it holds the targets of the first numbers of a frame, which say where the body is, and only those.
class ClipNetwork final : public MotionNetworkInterface {
public:
    using Clip = std::function<MotionClip(std::size_t frames)>;

    explicit ClipNetwork(Clip clip) : m_clip(std::move(clip)) {
    }

    ToolResult<void> evaluate(const DenoiserInput& input, std::span<float> finished) override {
        const bool isStart = input.m_time == 0.0 && input.m_words == nullptr && input.m_mask.empty();
        if (isStart) {
            m_noise.assign(input.m_noisy.begin(), input.m_noisy.end());
            m_seen = Motion::worldFeatures(m_clip(input.m_frames)).m_values;
        }
        for (std::size_t index = 0; index < finished.size(); ++index) {
            finished[index] = (m_seen[index] - MEAN) / SPREAD + m_noiseShare * m_noise[index];
        }
        for (std::size_t row = 0; row < finished.size(); row += finished.size() / input.m_frames) {
            finished[row + Layout::ROOT_X] += static_cast<float>(input.m_time) * m_drift / SPREAD;
        }
        for (std::size_t index = 0; index < input.m_mask.size(); ++index) {
            const bool isPath = index % (finished.size() / input.m_frames) < Layout::POSITIONS;
            finished[index] = isPath && input.m_mask[index] != 0.0F ? input.m_targets[index] : finished[index];
        }
        if (m_breaks && m_breaks(m_noise)) {
            finished[7] = std::numeric_limits<float>::quiet_NaN();
        }
        if (isStart) {
            m_windows.emplace_back(finished.size(), 0.0F);
            m_frames.push_back(input.m_frames);
        } else if (input.m_time == 0.0 && !input.m_mask.empty()) {
            m_windows.back().assign(input.m_mask.begin(), input.m_mask.end());
        }
        if (!input.m_mask.empty()) {
            m_targets.assign(input.m_targets.begin(), input.m_targets.end());
        }
        return ToolResult<void>::success();
    }
    ToolResult<double> likelySeconds(const EncodedText&) override {
        return ToolResult<double>::success(2.5);
    }
    ToolResult<std::vector<float>> wordsVector(const EncodedText&) override {
        return ToolResult<std::vector<float>>::success({1.0F, 0.0F});
    }
    ToolResult<std::vector<float>> clipVector(std::span<const float> features, std::size_t) override {
        EXPECT_FALSE(features.empty());
        const float match = m_matches.empty() ? 1.0F : m_matches.front();
        m_matches.erase(m_matches.begin(), m_matches.empty() ? m_matches.begin() : m_matches.begin() + 1);
        return ToolResult<std::vector<float>>::success({match, 0.0F});
    }

    float m_noiseShare = 0.0F;
    /// How far the clip it sees goes to the left from the first step to the finished clip, in metres.
    float m_drift = 0.0F;
    /// How well its clips match, in the order they are asked about.
    std::vector<float> m_matches;
    std::function<bool(const std::vector<float>& noise)> m_breaks;
    /// The mask of every clip made at its first step, and its frames.
    std::vector<std::vector<float>> m_windows;
    std::vector<std::size_t> m_frames;
    /// The targets of the last step that had any.
    std::vector<float> m_targets;
    /// The noise of the clip it sees.
    std::vector<float> m_noise;

private:
    Clip m_clip;
    std::vector<float> m_seen;
};

class MotionGeneratorTest : public Motion::Test::ClipFixture {
protected:
    void SetUp() override {
        ClipFixture::SetUp();
        auto limits = Motion::canonicalLimits(*m_model);
        ASSERT_TRUE(limits) << limits.error().m_message;
        m_limits = std::move(limits).value();
        const std::size_t width = Layout::width(m_canonical.m_names.size());
        m_info.m_version = "test";
        m_info.m_skeleton = m_canonical;
        m_info.m_mean.assign(width, MEAN);
        m_info.m_spread.assign(width, SPREAD);
        m_info.m_steps = 3;
        m_info.m_styles = {"Robot"};
        m_info.m_licence = "CC-BY-4.0";
        m_info.m_credits = {"the makers of the captures"};
        m_info.m_terms = {"release"};
    }

    /// The canonical body going forward at 1 m/s, faster by `gain` every second, with its thighs swinging against each
    /// other.
    [[nodiscard]] MotionClip stride(std::size_t frames, double gain = 0.0) const {
        MotionClip clip = standing(frames);
        clip.m_contacts.assign(frames, {});
        const std::size_t bones = m_canonical.m_names.size();
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const double phase = 2.0 * std::numbers::pi * static_cast<double>(frame) / static_cast<double>(PERIOD);
            Mat3d* row = clip.m_rotations.data() + frame * bones;
            row[bone("upperleg01.L")] = row[bone("upperleg01.L")] * aboutX(0.4 * std::sin(phase));
            row[bone("upperleg01.R")] = row[bone("upperleg01.R")] * aboutX(-0.4 * std::sin(phase));
            const double seconds = static_cast<double>(frame) / 30.0;
            clip.m_rootPositions[frame].z += seconds + 0.5 * gain * seconds * seconds;
        }
        return clip;
    }

    [[nodiscard]] MotionClip standing(std::size_t frames) const {
        MotionClip clip = restClip(frames);
        clip.m_contacts.assign(frames, {true, true, true, true});
        return clip;
    }

    /// Writes `clip` beside the requests.
    void save(const MotionClip& clip, const std::string& name) const {
        ASSERT_TRUE(Common::writeFileText(m_folder.path() / name, Motion::writeClipJson(clip)));
    }

    [[nodiscard]] MotionClip read(const std::string& name) const {
        return Motion::parseClipJson(Common::readFileText(m_folder.path() / name).value()).value();
    }

    /// What a network that sees `clip` makes of `request`.
    [[nodiscard]] ToolResult<GeneratedClips> generate(ClipNetwork& network, const MotionRequest& request) {
        auto generator = MotionGenerator::create(m_encoder, network, m_info, m_canonical, m_limits);
        EXPECT_TRUE(generator) << generator.error().m_message;
        return generator.value().generate(request, m_folder.path());
    }

    /// The numbers of `frame` that the mask of window `window` holds.
    [[nodiscard]] std::size_t heldNumbers(const ClipNetwork& network, std::size_t window, std::size_t frame) const {
        const std::size_t width = m_info.m_mean.size();
        const auto row = network.m_windows.at(window).begin() + static_cast<std::ptrdiff_t>(frame * width);
        return static_cast<std::size_t>(std::count(row, row + static_cast<std::ptrdiff_t>(width), 1.0F));
    }

    /// The number the network was last told to hold for `feature` in `frame`.
    [[nodiscard]] double heldValue(const ClipNetwork& network, std::size_t frame, std::size_t feature) const {
        return network.m_targets.at(frame * m_info.m_mean.size() + feature) * SPREAD + MEAN;
    }

    static void expectSamePose(const MotionClip& a, std::size_t frame, const MotionClip& b, std::size_t other) {
        const auto left = Motion::clipWorldPose(a, frame);
        const auto right = Motion::clipWorldPose(b, other);
        for (std::size_t bone = 0; bone < left.size(); ++bone) {
            SCOPED_TRACE(a.m_skeleton.m_names[bone]);
            expectNear(left[bone].translation, right[bone].translation, 1e-6);
            expectNear(left[bone].rotation, right[bone].rotation, 1e-6);
        }
    }

    Motion::ClipLimits m_limits;
    ModelInfo m_info;
    OneWordEncoder m_encoder;
    TestData::TemporaryFolder m_folder;
};

TEST_F(MotionGeneratorTest, TheSameRequestGivesTheSameClipAndAnotherSeedAnother) {
    ClipNetwork network([&](std::size_t frames) { return stride(frames); });
    network.m_noiseShare = 0.002F;
    MotionRequest request{.m_name = "walk", .m_prompt = "a person walks", .m_seconds = 2.0, .m_seed = 5};
    const auto first = generate(network, request);
    const auto again = generate(network, request);
    request.m_seed = 6;
    const auto other = generate(network, request);
    ASSERT_TRUE(first) << first.error().m_message;
    const std::string text = Motion::writeClipJson(first.value().m_takes[0].m_clip);
    EXPECT_EQ(text, Motion::writeClipJson(again.value().m_takes[0].m_clip));
    EXPECT_NE(first.value().m_takes[0].m_clip.m_rootPositions, other.value().m_takes[0].m_clip.m_rootPositions);
    EXPECT_EQ(Motion::frameCount(first.value().m_takes[0].m_clip), 61u);
}

TEST_F(MotionGeneratorTest, ATakeThatDoesNotDoWhatThePromptSaysComesLast) {
    ClipNetwork network([&](std::size_t frames) { return stride(frames); });
    network.m_noiseShare = 0.002F;
    MotionRequest request{
        .m_name = "walk", .m_prompt = "a person walks backward", .m_seconds = 2.0, .m_seed = 1, .m_takes = 2};
    const auto wrong = generate(network, request);
    ASSERT_TRUE(wrong) << wrong.error().m_message;
    EXPECT_FALSE(wrong.value().m_takes[0].m_disagreements.empty());

    std::size_t made = 0;
    ClipNetwork mixed([&](std::size_t frames) {
        MotionClip clip = stride(frames);
        if (made++ > 0) {
            for (Vec3d& root : clip.m_rootPositions) {
                root.z = -root.z;
            }
        }
        return clip;
    });
    const auto ranked = generate(mixed, request);
    ASSERT_TRUE(ranked) << ranked.error().m_message;
    ASSERT_THAT(ranked.value().m_takes, SizeIs(2));
    EXPECT_EQ(ranked.value().m_takes[0].m_seed, 2u);
    EXPECT_TRUE(ranked.value().m_takes[0].m_disagreements.empty());
}

TEST_F(MotionGeneratorTest, TheTakeWhoseFeetSlideLeastComesFirst) {
    std::size_t made = 0;
    ClipNetwork network([&](std::size_t frames) {
        MotionClip clip = standing(frames);
        const double speed = std::array{0.3, 0.05, 0.6}.at(made++);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            clip.m_rootPositions[frame].x += speed * static_cast<double>(frame) / 30.0;
        }
        return clip;
    });
    const auto clips =
        generate(network, {.m_name = "idle", .m_prompt = "a person stands", .m_seconds = 2.0, .m_takes = 3});
    ASSERT_TRUE(clips) << clips.error().m_message;
    ASSERT_THAT(clips.value().m_takes, SizeIs(3));
    EXPECT_EQ(clips.value().m_takes[0].m_seed, 1u);
    EXPECT_NEAR(clips.value().m_takes[0].m_footSkate, 0.05, 1e-3);
    EXPECT_EQ(clips.value().m_takes[1].m_seed, 0u);
    EXPECT_EQ(clips.value().m_takes[2].m_seed, 2u);
}

TEST_F(MotionGeneratorTest, OfTakesAsGoodTheOneThatMatchesThePromptBestComesFirst) {
    ClipNetwork network([&](std::size_t frames) { return standing(frames); });
    network.m_matches = {0.2F, 0.7F, 0.5F};
    const auto clips =
        generate(network, {.m_name = "idle", .m_prompt = "a person stands", .m_seconds = 2.0, .m_takes = 3});
    ASSERT_TRUE(clips) << clips.error().m_message;
    ASSERT_THAT(clips.value().m_takes, SizeIs(3));
    EXPECT_EQ(clips.value().m_takes[0].m_seed, 1u);
    EXPECT_NEAR(clips.value().m_takes[0].m_match.value_or(0.0), 0.7, 1e-6);
    EXPECT_EQ(clips.value().m_takes[1].m_seed, 2u);
}

TEST_F(MotionGeneratorTest, ABrokenTakeIsDroppedAndTheOthersGoOn) {
    ClipNetwork network([&](std::size_t frames) { return standing(frames); });
    const float first = normalNoise(4, 1)[0] * 5.0F;
    network.m_breaks = [&](const std::vector<float>& noise) { return noise[0] == first; };
    const auto clips = generate(
        network, {.m_name = "idle", .m_prompt = "a person stands", .m_seconds = 2.0, .m_seed = 3, .m_takes = 3});
    ASSERT_TRUE(clips) << clips.error().m_message;
    EXPECT_THAT(clips.value().m_takes, SizeIs(2));
    ASSERT_THAT(clips.value().m_dropped, SizeIs(1));
    EXPECT_EQ(clips.value().m_dropped[0].m_seed, 4u);
    EXPECT_THAT(clips.value().m_dropped[0].m_reason, HasSubstr("step 1 of 3"));

    network.m_breaks = [](const std::vector<float>&) { return true; };
    const auto none = generate(network, {.m_name = "idle", .m_prompt = "a person stands", .m_seconds = 2.0});
    ASSERT_FALSE(none);
    EXPECT_THAT(none.error().m_message, HasSubstr("not finite"));
}

TEST_F(MotionGeneratorTest, AClipHoldsItsStartAndEndPoseExactly) {
    save(stride(50), "walk.clip.json");
    MotionClip crouched = standing(40);
    for (Vec3d& root : crouched.m_rootPositions) {
        root.y -= 0.1;
    }
    save(crouched, "crouch.clip.json");
    ClipNetwork network([&](std::size_t frames) { return standing(frames); });
    const auto clips = generate(
        network,
        {.m_name = "stop",
         .m_prompt = "a person stops",
         .m_seconds = 3.0,
         .m_poses = {
             {.m_clip = "walk.clip.json", .m_frame = 40, .m_at = 0.0},
             {.m_clip = "crouch.clip.json", .m_frame = 0, .m_place = std::pair{0.2, 1.0}, .m_heading = 90.0}}});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const MotionClip& clip = clips.value().m_takes[0].m_clip;
    ASSERT_EQ(Motion::frameCount(clip), 91u);
    const auto placed = [&](const std::string& name, std::size_t frame, double x, double z, double turn) {
        const MotionClip turned = Motion::movedClip(read(name), {.m_turn = turn});
        const Vec3d& root = turned.m_rootPositions[frame];
        return Motion::movedClip(turned, {.m_x = x - root.x, .m_z = z - root.z});
    };
    expectSamePose(clip, 0, placed("walk.clip.json", 40, 0.0, 0.0, 0.0), 40);
    expectSamePose(clip, 90, placed("crouch.clip.json", 0, 0.2, 1.0, std::numbers::pi / 2.0), 0);
    for (std::size_t bone = 1; bone < m_canonical.m_names.size(); ++bone) {
        expectNear(Motion::frameRotations(clip, 45)[bone], m_canonical.m_rest[bone].rotation, 1e-6);
    }
    EXPECT_NEAR(clips.value().m_takes[0].m_repair.m_after.m_angle, 0.0, 1e-6);
    ASSERT_FALSE(network.m_windows.empty());
    EXPECT_EQ(network.m_frames.back(), 30u + 91u + 30u) << "a second of each clip goes around the new one";
    EXPECT_EQ(heldNumbers(network, 0, 30), m_info.m_mean.size());
    EXPECT_EQ(heldNumbers(network, 0, 31), 0u);
    EXPECT_NEAR(heldValue(network, 30, Layout::HEIGHT), m_canonical.m_rest[0].translation.y, 1e-5);
    EXPECT_NEAR(heldValue(network, 30, Layout::POSITIONS + 2), 0.0, 0.01)
        << "a body that walks on is above its smoothed path";
    EXPECT_EQ(heldNumbers(network, 0, 120), m_info.m_mean.size());
}

TEST_F(MotionGeneratorTest, AnEndPoseWithoutAPlaceLeavesItOpen) {
    save(standing(1), "stand.clip.json");
    ClipNetwork network([&](std::size_t frames) { return stride(frames); });
    const auto clips = generate(
        network,
        {.m_name = "stop",
         .m_prompt = "a person stops",
         .m_seconds = 3.0,
         .m_poses = {{.m_clip = "stand.clip.json", .m_frame = 0}}});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const MotionClip& clip = clips.value().m_takes[0].m_clip;
    EXPECT_GT(clip.m_rootPositions.back().z, 2.4) << "as far as the network goes";
    expectNear(
        Motion::frameRotations(clip, 90)[bone("upperleg01.L")],
        m_canonical.m_rest[bone("upperleg01.L")].rotation,
        1e-6);
    EXPECT_EQ(heldNumbers(network, 0, 90), m_info.m_mean.size() - 2);
    EXPECT_EQ(heldNumbers(network, 0, 0), 4u) << "it still starts at the origin, facing forward";
}

TEST_F(MotionGeneratorTest, FramesOfAPoseCountAtThirtyASecond) {
    MotionClip rising = Motion::resampleClip(stride(31), 1.0 / 60.0);
    save(rising, "walk.clip.json");
    ClipNetwork network([&](std::size_t frames) { return standing(frames); });
    const auto clips = generate(
        network,
        {.m_name = "stop",
         .m_prompt = "a person stops",
         .m_seconds = 3.0,
         .m_poses = {{.m_clip = "walk.clip.json", .m_frame = 9, .m_at = 0.0}}});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const std::size_t thigh = bone("upperleg01.L");
    expectNear(
        Motion::frameRotations(clips.value().m_takes[0].m_clip, 0)[thigh],
        Motion::frameRotations(stride(31), 9)[thigh],
        1e-6);
}

TEST_F(MotionGeneratorTest, AClosedLoopStaysInsideTheLimitsOfTheJoints) {
    const std::size_t knee = bone("lowerleg01.L");
    const Mat3d& above = m_rest[static_cast<std::size_t>(m_canonical.m_parents[knee])].rotation;
    MotionClip straight = standing(1);
    straight.m_rotations[knee] = Common::transpose(above) * aboutX(-0.8) * m_rest[knee].rotation;
    (void)Motion::limitJoints(straight, m_limits);
    const Mat3d furthest = straight.m_rotations[knee];
    ClipNetwork network([&](std::size_t frames) {
        MotionClip clip = stride(frames);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            clip.m_rotations[frame * m_canonical.m_names.size() + knee] =
                Common::transpose(above) * aboutX(0.05 * std::exp2(static_cast<double>(frame) / 6.0 - 11.0)) * above *
                furthest;
        }
        return clip;
    });
    const auto clips =
        generate(network, {.m_name = "walk", .m_prompt = "a person walks", .m_seconds = 1.2, .m_loops = true});
    ASSERT_TRUE(clips) << clips.error().m_message;
    MotionClip clip = clips.value().m_takes[0].m_clip;
    for (const Motion::JointCorrection& joint : Motion::limitJoints(clip, m_limits)) {
        EXPECT_LT(joint.m_angle, 1e-6) << joint.m_bone;
    }
}

TEST_F(MotionGeneratorTest, ALoopComesBackToItsStartEveryPass) {
    ClipNetwork network([&](std::size_t frames) { return stride(frames); });
    network.m_noiseShare = 0.0005F;
    const auto clips =
        generate(network, {.m_name = "walk", .m_prompt = "a person walks", .m_seconds = 1.2, .m_loops = true});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const GeneratedTake& take = clips.value().m_takes[0];
    ASSERT_TRUE(take.m_clip.m_loops);
    ASSERT_EQ(Motion::frameCount(take.m_clip), PERIOD + 1);
    const Motion::GroundMove pass = Motion::passOf(take.m_clip);
    EXPECT_NEAR(pass.m_z, 1.2, 0.02);
    expectSamePose(take.m_clip, PERIOD, Motion::movedClip(take.m_clip, pass), 0);
    ASSERT_TRUE(take.m_seamJolt);
    EXPECT_LE(*take.m_seamJolt, 1.5);
    EXPECT_NEAR(take.m_clip.m_rootPositions[0].z, 0.0, 1e-9);
    ASSERT_FALSE(network.m_windows.empty());
    const std::size_t heal = network.m_windows.size() - 1;
    EXPECT_EQ(network.m_frames[heal], 61u);
    EXPECT_EQ(heldNumbers(network, heal, 21), m_info.m_mean.size());
    EXPECT_EQ(heldNumbers(network, heal, 22), 0u);
    EXPECT_EQ(heldNumbers(network, heal, 38), 0u);
    EXPECT_EQ(heldNumbers(network, heal, 39), m_info.m_mean.size());
}

TEST_F(MotionGeneratorTest, TheSeamOfALoopIsWhatTheNetworkMakesOfIt) {
    std::size_t asked = 0;
    ClipNetwork network([&](std::size_t frames) {
        MotionClip clip = ++asked == 1 ? stride(frames) : standing(frames);
        return clip;
    });
    const auto clips =
        generate(network, {.m_name = "walk", .m_prompt = "a person walks", .m_seconds = 1.2, .m_loops = true});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const MotionClip& clip = clips.value().m_takes[0].m_clip;
    const std::size_t thigh = bone("upperleg01.L");
    expectNear(Motion::frameRotations(clip, 0)[thigh], m_canonical.m_rest[thigh].rotation, 1e-6);
    expectNear(Motion::frameRotations(clip, PERIOD)[thigh], m_canonical.m_rest[thigh].rotation, 1e-6);
}

TEST_F(MotionGeneratorTest, AMotionThatNeverComesBackMakesNoLoop) {
    std::size_t asked = 0;
    ClipNetwork network([&](std::size_t frames) {
        ++asked;
        return stride(frames, 1.0);
    });
    const auto clips =
        generate(network, {.m_name = "walk", .m_prompt = "a person walks", .m_seconds = 1.2, .m_loops = true});
    ASSERT_FALSE(clips);
    EXPECT_THAT(clips.error().m_message, HasSubstr("the closest two frames are"));
    EXPECT_EQ(asked, 2u) << "one more try with other noise";
}

TEST_F(MotionGeneratorTest, AnEditLeavesEveryFrameAroundItAsItIs) {
    MotionClip source = stride(121);
    source.m_provenance.m_terms = "pending";
    source.m_provenance.m_attribution = "another maker";
    source.m_loops = true;
    save(source, "walk.clip.json");
    ClipNetwork network([&](std::size_t frames) { return standing(frames); });
    const auto clips = generate(
        network,
        {.m_name = "walk",
         .m_prompt = "a person stops for a moment",
         .m_edit = Motion::RequestedEdit{.m_clip = "walk.clip.json", .m_from = 1.5, .m_to = 2.5}});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const MotionClip before = read("walk.clip.json");
    const MotionClip& after = clips.value().m_takes[0].m_clip;
    ASSERT_EQ(Motion::frameCount(after), 121u);
    const std::size_t thigh = bone("upperleg01.L");
    const auto bones = static_cast<std::ptrdiff_t>(m_canonical.m_names.size());
    for (std::size_t frame = 0; frame < 121; ++frame) {
        SCOPED_TRACE(frame);
        if (frame >= 45 && frame <= 75) {
            continue;
        }
        const auto row = static_cast<std::ptrdiff_t>(frame) * bones;
        EXPECT_EQ(
            std::memcmp(
                &before.m_rotations[static_cast<std::size_t>(row)],
                &after.m_rotations[static_cast<std::size_t>(row)],
                sizeof(Mat3d) * static_cast<std::size_t>(bones)),
            0);
        EXPECT_EQ(std::memcmp(&before.m_rootPositions[frame], &after.m_rootPositions[frame], sizeof(Vec3d)), 0);
        EXPECT_EQ(before.m_contacts[frame], after.m_contacts[frame]);
    }
    expectNear(Motion::frameRotations(after, 60)[thigh], m_canonical.m_rest[thigh].rotation, 1e-6);
    EXPECT_NEAR(after.m_rootPositions[60].z, 2.0, 0.3) << "in step with the frames around it";
    EXPECT_TRUE(after.m_loops);
    EXPECT_EQ(after.m_provenance.m_terms, "pending");
    EXPECT_EQ(after.m_provenance.m_attribution, "the makers of the captures; another maker");
}

TEST_F(MotionGeneratorTest, AnEditOfTheFirstFramesStartsWhereTheClipDid) {
    MotionClip source = Motion::movedClip(stride(121), {.m_x = 3.0});
    source.m_loops = true;
    save(source, "walk.clip.json");
    ClipNetwork network([&](std::size_t frames) { return stride(frames); });
    const auto clips = generate(
        network,
        {.m_name = "walk",
         .m_prompt = "a person walks",
         .m_edit = Motion::RequestedEdit{.m_clip = "walk.clip.json", .m_from = 0.0, .m_to = 1.0}});
    ASSERT_TRUE(clips) << clips.error().m_message;
    EXPECT_NEAR(clips.value().m_takes[0].m_clip.m_rootPositions[0].x, 3.0, 0.01);
    EXPECT_NEAR(clips.value().m_takes[0].m_clip.m_rootPositions[0].z, 0.0, 0.1);
    EXPECT_EQ(heldNumbers(network, 0, 0), 2u);
    EXPECT_FALSE(clips.value().m_takes[0].m_clip.m_loops) << "its first frame is another now";
}

TEST_F(MotionGeneratorTest, APathPassesItsPoints) {
    ClipNetwork network([&](std::size_t frames) { return stride(frames); });
    const auto clips = generate(
        network,
        {.m_name = "patrol",
         .m_prompt = "a person walks",
         .m_path = {
             {.m_at = 1.0, .m_x = 0.5, .m_z = 1.0},
             {.m_at = 2.0, .m_x = 1.0, .m_z = 1.0},
             {.m_at = 3.0, .m_x = 1.0, .m_z = 0.0},
             {.m_at = 4.0, .m_x = 0.0, .m_z = -0.5, .m_heading = -90.0},
             {.m_at = 5.0, .m_x = -1.0, .m_z = 0.0}}});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const GeneratedTake& take = clips.value().m_takes[0];
    EXPECT_EQ(Motion::frameCount(take.m_clip), 151u) << "as long as its last point needs";
    const std::vector<Vec3d> path = Motion::smoothRootPath(take.m_clip.m_rootPositions, 1.0 / 30.0);
    expectNear(Vec3d{path[0].x, 0.0, path[0].z}, Vec3d{0.0, 0.0, 0.0}, 1e-3);
    expectNear(Vec3d{path[60].x, 0.0, path[60].z}, Vec3d{1.0, 0.0, 1.0}, 1e-3);
    expectNear(Vec3d{path[120].x, 0.0, path[120].z}, Vec3d{0.0, 0.0, -0.5}, 1e-3);
    EXPECT_NEAR(Motion::rootHeading(take.m_clip, 120), -std::numbers::pi / 2.0, 1e-3);
    EXPECT_GT(take.m_repair.m_before.m_angle, 1.0);
    EXPECT_LT(take.m_repair.m_after.m_place, 1e-3);
    EXPECT_EQ(heldNumbers(network, 0, 60), 2u);
    EXPECT_EQ(heldNumbers(network, 0, 120), 4u);
}

TEST_F(MotionGeneratorTest, ANetworkThatMissesItsPathStillMovesSmoothly) {
    ClipNetwork network([&](std::size_t frames) { return stride(frames); });
    const auto clips = generate(
        network,
        {.m_name = "walk",
         .m_prompt = "a person walks",
         .m_seconds = 3.0,
         .m_path = {{.m_at = 1.0, .m_x = 0.6, .m_z = 0.8}, {.m_at = 3.0, .m_x = 0.0, .m_z = 4.0}}});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const MotionClip& clip = clips.value().m_takes[0].m_clip;
    EXPECT_LT(clips.value().m_takes[0].m_repair.m_after.m_place, 1e-5);
    for (std::size_t frame = 1; frame < Motion::frameCount(clip); ++frame) {
        const Vec3d step = clip.m_rootPositions[frame] - clip.m_rootPositions[frame - 1];
        EXPECT_LT(Common::length(step) * 30.0, 4.0) << frame;
    }
}

TEST_F(MotionGeneratorTest, APathMayStartAnywhere) {
    ClipNetwork network([&](std::size_t frames) { return stride(frames); });
    const auto clips = generate(
        network,
        {.m_name = "walk",
         .m_prompt = "a person walks",
         .m_seconds = 2.0,
         .m_path = {{.m_at = 0.0, .m_x = 5.0, .m_z = 7.0}, {.m_at = 2.0, .m_x = 5.0, .m_z = 8.5}}});
    ASSERT_TRUE(clips) << clips.error().m_message;
    EXPECT_LT(clips.value().m_takes[0].m_repair.m_before.m_place, 0.1) << "the network starts every clip at 0, 0";
    EXPECT_NEAR(clips.value().m_takes[0].m_clip.m_rootPositions[0].x, 5.0, 0.01);
}

TEST_F(MotionGeneratorTest, APoseCountsMoreThanAReachAtTheSameTime) {
    save(standing(1), "stand.clip.json");
    ClipNetwork network([&](std::size_t frames) { return standing(frames); });
    const auto clips = generate(
        network,
        {.m_name = "stand",
         .m_prompt = "a person stands",
         .m_seconds = 2.0,
         .m_poses = {{.m_clip = "stand.clip.json", .m_frame = 0, .m_at = 1.0}},
         .m_reaches = {{.m_limb = Motion::Limb::RIGHT_HAND, .m_at = 1.0, .m_place = {0.0, 2.0, 0.0}}}});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const std::size_t wrist = bone("wrist.R");
    EXPECT_NEAR(heldValue(network, 30, Layout::POSITIONS + 3 * wrist + 1), m_rest[wrist].translation.y, 1e-5);
}

TEST_F(MotionGeneratorTest, AHandReachesItsPlace) {
    ClipNetwork network([&](std::size_t frames) { return standing(frames); });
    network.m_drift = 0.3F;
    const Vec3d rest = m_rest[bone("wrist.R")].translation;
    const Vec3d place = rest + Vec3d{0.1, 0.2, 0.15};
    const auto clips = generate(
        network,
        {.m_name = "press",
         .m_prompt = "a person presses a button",
         .m_seconds = 2.0,
         .m_reaches = {{.m_limb = Motion::Limb::RIGHT_HAND, .m_at = 1.0, .m_place = place}}});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const auto world = Motion::clipWorldPose(clips.value().m_takes[0].m_clip, 30);
    expectNear(world[bone("wrist.R")].translation, place, 1e-3);
    EXPECT_NEAR(heldValue(network, 30, Layout::POSITIONS + 3 * bone("wrist.R")), place.x - 0.1, 1e-5)
        << "the step before the last saw the body a third of its drift to the left";
}

TEST_F(MotionGeneratorTest, ALongClipIsMadeInWindowsThatShareASecond) {
    std::vector<float> starts;
    ClipNetwork network([&](std::size_t frames) {
        MotionClip clip = stride(frames);
        for (std::size_t frame = 0; !starts.empty() && frame < frames; ++frame) {
            Mat3d& arm = clip.m_rotations[frame * m_canonical.m_names.size() + bone("lowerarm01.R")];
            arm = arm * aboutX(-0.6);
        }
        starts.push_back(network.m_noise[0]);
        return clip;
    });
    const auto clips = generate(network, {.m_name = "walk", .m_prompt = "a person walks", .m_seconds = 14.0});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const MotionClip& clip = clips.value().m_takes[0].m_clip;
    ASSERT_EQ(Motion::frameCount(clip), 421u);
    ASSERT_THAT(network.m_frames, SizeIs(2));
    EXPECT_EQ(network.m_frames[0], 301u);
    EXPECT_EQ(network.m_frames[1], 150u);
    EXPECT_NE(starts[0], starts[1]) << "every window has its own noise";
    EXPECT_EQ(heldNumbers(network, 1, 29), m_info.m_mean.size());
    EXPECT_EQ(heldNumbers(network, 1, 30), 0u);
    EXPECT_NEAR(clip.m_rootPositions[300].z, 10.0, 0.1);
    EXPECT_NEAR(clip.m_rootPositions[420].z, 14.0, 0.4) << "the second window goes on from the first";
    const std::size_t arm = bone("lowerarm01.R");
    const auto bend = [&](std::size_t frame) {
        return Motion::rotationAngle(
            Common::transpose(m_canonical.m_rest[arm].rotation) * Motion::frameRotations(clip, frame)[arm]);
    };
    EXPECT_LT(bend(301), 0.1) << "what the second window sees otherwise comes in slowly";
    EXPECT_NEAR(bend(320), 0.6, 1e-3);
}

TEST_F(MotionGeneratorTest, AShortClipIsTheLiveliestPartOfALongerOne) {
    ClipNetwork network([&](std::size_t frames) {
        MotionClip clip = standing(frames);
        for (std::size_t frame = 30; frame < 42; ++frame) {
            Mat3d& arm = clip.m_rotations[frame * m_canonical.m_names.size() + bone("lowerarm01.R")];
            arm = arm * aboutX(-0.08 * static_cast<double>(std::min(frame - 30, 42 - frame)));
        }
        return clip;
    });
    const auto clips = generate(network, {.m_name = "punch", .m_prompt = "a person punches", .m_seconds = 0.5});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const MotionClip& clip = clips.value().m_takes[0].m_clip;
    ASSERT_EQ(Motion::frameCount(clip), 16u);
    double furthest = 0.0;
    for (std::size_t frame = 0; frame < 16; ++frame) {
        const Mat3d& arm = Motion::frameRotations(clip, frame)[bone("lowerarm01.R")];
        furthest = std::max(
            furthest,
            Motion::rotationAngle(Common::transpose(m_canonical.m_rest[bone("lowerarm01.R")].rotation) * arm));
    }
    EXPECT_NEAR(furthest, 0.48, 1e-3);
}

TEST_F(MotionGeneratorTest, APlainClipStartsAtTheOriginFacingForward) {
    ClipNetwork network([&](std::size_t frames) { return Motion::movedClip(stride(frames), {.m_turn = 2.0}); });
    const auto clips = generate(network, {.m_name = "walk", .m_prompt = "a person walks"});
    ASSERT_TRUE(clips) << clips.error().m_message;
    const MotionClip& clip = clips.value().m_takes[0].m_clip;
    EXPECT_EQ(Motion::frameCount(clip), 76u) << "as long as the model expects";
    EXPECT_NEAR(Motion::rootHeading(clip, 0), 0.0, 1e-6);
    EXPECT_NEAR(clip.m_rootPositions[0].x, 0.0, 1e-9);
    EXPECT_NEAR(clip.m_rootPositions[75].z, 2.5, 0.3);
}

TEST_F(MotionGeneratorTest, AClipSaysWhereItComesFrom) {
    ClipNetwork network([&](std::size_t frames) { return standing(frames); });
    m_info.m_terms = {"release", "demo", "pending"};
    const MotionRequest request{
        .m_name = "idle", .m_prompt = "a person stands", .m_seconds = 2.0, .m_seed = 9, .m_hands = "relaxed"};
    const auto clips = generate(network, request);
    ASSERT_TRUE(clips) << clips.error().m_message;
    const MotionClip& clip = clips.value().m_takes[0].m_clip;
    EXPECT_EQ(clip.m_name, "idle");
    EXPECT_EQ(clip.m_hands, "relaxed");
    EXPECT_EQ(clip.m_provenance.m_source, "md-motion/test");
    EXPECT_EQ(clip.m_provenance.m_take, Motion::hashMotionRequest(request, m_folder.path()).value() + ":9");
    EXPECT_EQ(clip.m_provenance.m_licence, "CC-BY-4.0");
    EXPECT_EQ(clip.m_provenance.m_attribution, "the makers of the captures");
    EXPECT_EQ(clip.m_provenance.m_terms, "demo");
}

TEST_F(MotionGeneratorTest, NamesTheNearestCaptionsAndWarnsWhenTheyAreFar) {
    ClipNetwork network([&](std::size_t frames) { return standing(frames); });
    m_info.m_captions = {
        {"a person sits", "a/1_0"},
        {"a person stands", "a/2_0"},
        {"a person stands", "a/3_0"},
        {"a person waits", "a/4_0"},
        {"a person jumps", "a/5_0"}};
    m_info.m_captionVectors = {0.1F, 0.9F, 0.9F, 0.1F, 0.8F, 0.1F, 0.6F, 0.1F, 0.2F, 0.9F};
    m_encoder.m_left = " and so on";
    const MotionRequest request{.m_name = "idle", .m_prompt = "a person stands", .m_seconds = 2.0};
    const auto clips = generate(network, request);
    ASSERT_TRUE(clips) << clips.error().m_message;
    ASSERT_THAT(clips.value().m_nearest, SizeIs(3));
    EXPECT_EQ(clips.value().m_nearest[0].m_caption.m_segment, "a/2_0");
    EXPECT_NEAR(clips.value().m_nearest[0].m_likeness, 0.9, 1e-6);
    EXPECT_EQ(clips.value().m_nearest[1].m_caption.m_text, "a person waits");
    EXPECT_EQ(clips.value().m_nearest[2].m_caption.m_text, "a person jumps");
    EXPECT_FALSE(clips.value().m_isFarFromLearned);
    EXPECT_EQ(clips.value().m_unread, " and so on");

    m_info.m_captionVectors[2] = 0.4F;
    m_info.m_captionVectors[4] = 0.3F;
    m_info.m_captionVectors[6] = 0.2F;
    EXPECT_TRUE(generate(network, request).value().m_isFarFromLearned);
}

TEST_F(MotionGeneratorTest, RefusesWhatItCannotDoByField) {
    save(standing(10), "stand.clip.json");
    MotionClip other = standing(10);
    other.m_skeleton.m_rest[3].translation.y += 0.05;
    save(other, "other.clip.json");
    ClipNetwork network([&](std::size_t frames) { return standing(frames); });
    const auto refusal = [&](const MotionRequest& request) {
        const auto clips = generate(network, request);
        return clips ? std::string("made") : clips.error().m_message;
    };
    const MotionRequest plain{.m_name = "a", .m_prompt = "a person stands", .m_seconds = 2.0};
    MotionRequest request = plain;
    request.m_style = "Zombie";
    EXPECT_THAT(refusal(request), HasSubstr("style: the model knows no style 'Zombie'"));
    request = plain;
    request.m_poses = {{.m_clip = "none.clip.json"}};
    EXPECT_THAT(refusal(request), HasSubstr("poses[0].clip: cannot open"));
    request.m_poses = {{.m_clip = "other.clip.json"}};
    EXPECT_THAT(refusal(request), HasSubstr("poses[0].clip: the clip is on another skeleton"));
    request.m_poses = {{.m_clip = "stand.clip.json", .m_frame = 10}};
    EXPECT_THAT(refusal(request), HasSubstr("poses[0].frame: the last frame of 'stand.clip.json' is 9"));
    request = plain;
    request.m_seconds.reset();
    request.m_edit = Motion::RequestedEdit{.m_clip = "stand.clip.json", .m_from = 0.0, .m_to = 0.5};
    EXPECT_THAT(refusal(request), HasSubstr("edit.to: is after the end of"));
    request = plain;
    request.m_path = {{.m_at = 1.0, .m_x = 20.0, .m_z = 0.0}};
    EXPECT_THAT(refusal(request), HasSubstr("path[0]"));
}

TEST_F(MotionGeneratorTest, RefusesAModelForOtherBones) {
    ClipNetwork network([&](std::size_t frames) { return standing(frames); });
    m_info.m_skeleton.m_rest[2].translation.x += 0.02;
    const auto generator = MotionGenerator::create(m_encoder, network, m_info, m_canonical, m_limits);
    ASSERT_FALSE(generator);
    EXPECT_EQ(generator.error().m_code, ToolErrorCode::UNSUPPORTED);
    EXPECT_THAT(generator.error().m_message, HasSubstr(m_canonical.m_names[2]));
}

}  // namespace
}  // namespace MakersDozen::Tools::MotionModel
