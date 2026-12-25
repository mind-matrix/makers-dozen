#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "MakersDozen/Tools/MotionModel/GgmlNetworks.h"
#include "MakersDozen/Tools/MotionModel/Sampling.h"
#include "TestData.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolResult;
using TestData::readArray;
using ::testing::HasSubstr;

/// A network whose finished clip is `value` everywhere, and not a number from the evaluation `m_breaksAt` on.
class ConstantNetwork final : public MotionNetworkInterface {
public:
    explicit ConstantNetwork(std::size_t breaksAt) : m_breaksAt(breaksAt) {
    }

    ToolResult<void> evaluate(const DenoiserInput&, std::span<float> finished) override {
        const bool isBroken = m_evaluations++ >= m_breaksAt;
        std::ranges::fill(finished, isBroken ? std::numeric_limits<float>::quiet_NaN() : 0.5F);
        return ToolResult<void>::success();
    }
    ToolResult<double> likelySeconds(const EncodedText&) override {
        return ToolResult<double>::success(2.0);
    }
    ToolResult<std::vector<float>> wordsVector(const EncodedText&) override {
        return ToolResult<std::vector<float>>::success({});
    }
    ToolResult<std::vector<float>> clipVector(std::span<const float>, std::size_t) override {
        return ToolResult<std::vector<float>>::success({});
    }

    std::size_t m_evaluations = 0;

private:
    std::size_t m_breaksAt;
};

/// A network that sees every number of a frame grow by 0.1 a frame, but holds the targets of the first five.
class RisingNetwork final : public MotionNetworkInterface {
public:
    static constexpr std::size_t WIDTH = 6;

    ToolResult<void> evaluate(const DenoiserInput& input, std::span<float> finished) override {
        for (std::size_t index = 0; index < finished.size(); ++index) {
            const bool isHeld = !input.m_mask.empty() && index % WIDTH < 5 && input.m_mask[index] != 0.0F;
            finished[index] = isHeld ? input.m_targets[index] : 0.1F * static_cast<float>(index / WIDTH);
        }
        return ToolResult<void>::success();
    }
    ToolResult<double> likelySeconds(const EncodedText&) override {
        return ToolResult<double>::success(2.0);
    }
    ToolResult<std::vector<float>> wordsVector(const EncodedText&) override {
        return ToolResult<std::vector<float>>::success({});
    }
    ToolResult<std::vector<float>> clipVector(std::span<const float>, std::size_t) override {
        return ToolResult<std::vector<float>>::success({});
    }
};

TEST(SamplingTest, AMissedTargetLeavesNoJump) {
    constexpr std::size_t FRAMES = 10;
    constexpr std::size_t WIDTH = RisingNetwork::WIDTH;
    FeatureTargets targets;
    targets.m_values.assign(FRAMES * WIDTH, 7.0F);
    targets.m_mask.assign(FRAMES * WIDTH, 0.0F);
    for (const std::size_t frame : {0u, 4u, 7u, 8u, 9u}) {
        targets.m_mask[frame * WIDTH] = 1.0F;
    }
    RisingNetwork network;
    const auto finished = sampleClip(
        network,
        normalNoise(1, FRAMES * WIDTH),
        {.m_frames = FRAMES, .m_targets = [&](std::span<const float>) -> const FeatureTargets& { return targets; }},
        {.m_steps = 3, .m_targetGuidance = 1.0});
    ASSERT_TRUE(finished) << finished.error().m_message;
    for (std::size_t frame = 0; frame < 8; ++frame) {
        EXPECT_NEAR(finished.value()[frame * WIDTH], 0.1 * static_cast<double>(frame), 1e-5) << frame;
        EXPECT_NEAR(finished.value()[frame * WIDTH + 1], 0.1 * static_cast<double>(frame), 1e-5) << frame;
    }
    EXPECT_EQ(finished.value()[8 * WIDTH], 7.0F) << "between other targets it stays where it is held";
}

TEST(SamplingTest, MakesTheClipOfTheReference) {
    const auto network =
        GgmlMotionNetwork::create(TestData::dataFile("tiny/tiny-motion.gguf"), std::nullopt, {.m_threads = 1});
    ASSERT_TRUE(network) << network.error().m_message;
    const nlohmann::json cases = TestData::readJson(TestData::dataFile("tiny/cases.json"));
    const nlohmann::json& sample = cases.at("sample");
    EncodedText words{.m_pieces = {}, .m_vectors = readArray(sample.at("words")), .m_width = 64, .m_left = ""};
    words.m_pieces.resize(words.m_vectors.size() / words.m_width);
    const FeatureTargets targets{.m_values = readArray(sample.at("targets")), .m_mask = readArray(sample.at("mask"))};
    auto finished = sampleClip(
        *network.value(),
        readArray(sample.at("noise")),
        {.m_frames = cases.at("frames"),
         .m_words = &words,
         .m_style = sample.at("style").get<std::size_t>(),
         .m_targets = [&](std::span<const float>) -> const FeatureTargets& { return targets; }},
        {.m_steps = sample.at("steps"),
         .m_noiseWidth = sample.at("noiseWidth"),
         .m_textGuidance = sample.at("textGuidance"),
         .m_targetGuidance = sample.at("targetGuidance")});
    ASSERT_TRUE(finished) << finished.error().m_message;
    for (std::size_t index = 0; index < targets.m_mask.size(); ++index) {
        if (targets.m_mask[index] != 0.0F) {
            finished.value()[index] = targets.m_values[index];
        }
    }
    EXPECT_LT(TestData::largestDifference(finished.value(), readArray(sample.at("finished"))), 2e-3);
}

TEST(SamplingTest, RunsTheNetworkOnceAStepWithoutWordsOrTargets) {
    ConstantNetwork network(100);
    const auto finished = sampleClip(network, normalNoise(1, 12), {.m_frames = 3}, {.m_steps = 6});
    ASSERT_TRUE(finished);
    EXPECT_EQ(network.m_evaluations, 6u);
    EXPECT_EQ(finished.value(), std::vector<float>(12, 0.5F));
}

TEST(SamplingTest, NamesTheStepThatGaveNoNumber) {
    ConstantNetwork network(4);
    const auto finished = sampleClip(network, normalNoise(1, 12), {.m_frames = 3}, {.m_steps = 6});
    ASSERT_FALSE(finished);
    EXPECT_THAT(finished.error().m_message, HasSubstr("step 5 of 6"));
}

TEST(SamplingTest, NoiseIsTheSameOnEveryMachine) {
    const std::vector<float> noise = normalNoise(7, 5);
    const std::vector<double> expected = {
        0.7130298338875809, -0.23514359878547864, 1.6105563141402495, -1.3000776240143266, 1.8610639876437929};
    ASSERT_EQ(noise.size(), expected.size());
    for (std::size_t index = 0; index < noise.size(); ++index) {
        EXPECT_NEAR(noise[index], expected[index], 1e-6);
    }
}

TEST(SamplingTest, NoiseHasWidthOne) {
    const std::vector<float> noise = normalNoise(3, 200000);
    double sum = 0.0;
    double squares = 0.0;
    double within = 0.0;
    for (const float value : noise) {
        sum += value;
        squares += static_cast<double>(value) * value;
        within += std::abs(value) < 1.0F ? 1.0 : 0.0;
    }
    const auto count = static_cast<double>(noise.size());
    EXPECT_NEAR(sum / count, 0.0, 0.01);
    EXPECT_NEAR(squares / count, 1.0, 0.01);
    EXPECT_NEAR(within / count, 0.6827, 0.005);
}

}  // namespace
}  // namespace MakersDozen::Tools::MotionModel
