#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <fstream>

#include "MakersDozen/Tools/Common/Sha256.h"
#include "MakersDozen/Tools/MotionModel/GgmlNetworks.h"
#include "TestData.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolErrorCode;
using TestData::dataFile;
using TestData::largestDifference;
using TestData::readArray;
using TestData::TemporaryFolder;
using ::testing::AllOf;
using ::testing::ElementsAre;
using ::testing::HasSubstr;

/// How far another order of sums may take a number from PyTorch's.
constexpr double CLOSE = 1e-3;
/// The same for the text model, whose layers round what goes into them to 8 bits.
constexpr double CLOSE_IN_8_BITS = 0.06;

[[nodiscard]] std::unique_ptr<GgmlTextEncoder> tinyEncoder(const NetworkSettings& settings = {.m_threads = 1}) {
    const std::filesystem::path path = dataFile("tiny/tiny-text.gguf");
    return GgmlTextEncoder::create(path, Common::sha256OfFile(path).value(), settings).value();
}

[[nodiscard]] std::unique_ptr<GgmlMotionNetwork> tinyNetwork(const NetworkSettings& settings = {.m_threads = 1}) {
    return GgmlMotionNetwork::create(dataFile("tiny/tiny-motion.gguf"), std::nullopt, settings).value();
}

[[nodiscard]] nlohmann::json tinyCases() {
    return TestData::readJson(dataFile("tiny/cases.json"));
}

/// The words of a case, with one piece for every vector.
[[nodiscard]] EncodedText wordsOf(const std::string& file) {
    constexpr std::size_t WIDTH = 64;
    std::vector<float> vectors = readArray(file);
    std::vector<std::int32_t> pieces(vectors.size() / WIDTH);
    return {.m_pieces = std::move(pieces), .m_vectors = std::move(vectors), .m_width = WIDTH, .m_left = ""};
}

TEST(GgmlTextEncoderTest, GivesTheVectorsOfTheReference) {
    const auto encoder = tinyEncoder();
    const nlohmann::json cases = tinyCases();
    for (const nlohmann::json& expected : cases.at("text")) {
        const auto encoded = encoder->encode(expected.at("prompt").get<std::string>());
        ASSERT_TRUE(encoded) << encoded.error().m_message;
        EXPECT_EQ(encoded.value().m_pieces, expected.at("pieces").get<std::vector<std::int32_t>>());
        EXPECT_LT(
            largestDifference(encoded.value().m_vectors, readArray(expected.at("vectors").get<std::string>())),
            CLOSE_IN_8_BITS);
    }
}

TEST(GgmlTextEncoderTest, RefusesAMotionModel) {
    const std::filesystem::path path = dataFile("tiny/tiny-motion.gguf");
    const auto encoder = GgmlTextEncoder::create(path, Common::sha256OfFile(path).value());
    ASSERT_FALSE(encoder);
    EXPECT_THAT(encoder.error().m_message, HasSubstr("not a text model"));
}

TEST(GgmlMotionNetworkTest, FinishesClipsAsTheReferenceDoes) {
    const auto network = tinyNetwork();
    const nlohmann::json cases = tinyCases();
    for (const nlohmann::json& expected : cases.at("network")) {
        const std::vector<float> noisy = readArray(expected.at("noisy").get<std::string>());
        const std::vector<float> targets =
            expected.contains("targets") ? readArray(expected.at("targets")) : std::vector<float>{};
        const std::vector<float> mask =
            expected.contains("mask") ? readArray(expected.at("mask")) : std::vector<float>{};
        const std::optional<EncodedText> words =
            expected.contains("words") ? std::optional(wordsOf(expected.at("words"))) : std::nullopt;
        DenoiserInput input{
            .m_frames = cases.at("frames").get<std::size_t>(),
            .m_noisy = noisy,
            .m_time = expected.at("time").get<double>(),
            .m_targets = targets,
            .m_mask = mask,
            .m_words = words ? &*words : nullptr};
        if (expected.contains("style")) {
            input.m_style = expected.at("style").get<std::size_t>();
        }
        std::vector<float> finished(noisy.size());
        const auto done = network->evaluate(input, finished);
        ASSERT_TRUE(done) << done.error().m_message;
        EXPECT_LT(largestDifference(finished, readArray(expected.at("finished").get<std::string>())), CLOSE)
            << expected.at("name");
    }
}

TEST(GgmlMotionNetworkTest, FinishesAClipTheSameWithAnyNumberOfThreads) {
    const nlohmann::json expected = tinyCases().at("network").at(0);
    const std::vector<float> noisy = readArray(expected.at("noisy").get<std::string>());
    const DenoiserInput input{.m_frames = tinyCases().at("frames").get<std::size_t>(), .m_noisy = noisy, .m_time = 0.5};
    std::vector<float> alone(noisy.size());
    std::vector<float> shared(noisy.size());
    ASSERT_TRUE(tinyNetwork({.m_threads = 1})->evaluate(input, alone));
    ASSERT_TRUE(tinyNetwork({.m_threads = 2})->evaluate(input, shared));
    EXPECT_EQ(alone, shared);
}

TEST(GgmlMotionNetworkTest, FindsTheLengthTheReferenceFinds) {
    const auto network = tinyNetwork();
    const nlohmann::json cases = tinyCases();
    for (const nlohmann::json& expected : cases.at("length")) {
        const auto seconds = network->likelySeconds(wordsOf(expected.at("words")));
        ASSERT_TRUE(seconds) << seconds.error().m_message;
        EXPECT_DOUBLE_EQ(seconds.value(), expected.at("seconds").get<double>());
    }
}

TEST(GgmlMotionNetworkTest, DescribesWordsAndClipsAsTheReferenceDoes) {
    const auto network = tinyNetwork();
    const nlohmann::json expected = tinyCases().at("score");
    std::vector<float> features = readArray(expected.at("motion"));
    const ModelInfo& info = network->info();
    for (std::size_t index = 0; index < features.size(); ++index) {
        const std::size_t feature = index % info.m_mean.size();
        features[index] = features[index] * info.m_spread[feature] + info.m_mean[feature];
    }
    const auto clip = network->clipVector(features, features.size() / info.m_mean.size());
    const auto words = network->wordsVector(wordsOf(expected.at("words")));
    ASSERT_TRUE(clip) << clip.error().m_message;
    ASSERT_TRUE(words) << words.error().m_message;
    EXPECT_LT(largestDifference(clip.value(), readArray(expected.at("motionVector"))), CLOSE);
    EXPECT_LT(largestDifference(words.value(), readArray(expected.at("wordsVector"))), CLOSE);
}

TEST(GgmlMotionNetworkTest, SaysWhereItsClipsMayGo) {
    const auto network = tinyNetwork();
    const ModelInfo& info = network->info();
    EXPECT_EQ(info.m_version, "tiny");
    EXPECT_EQ(info.m_skeleton.m_names.size(), 27u);
    EXPECT_THAT(info.m_styles, ElementsAre("happy", "old", "robot"));
    EXPECT_THAT(info.m_terms, ElementsAre("release"));
    EXPECT_THAT(info.m_credits, ElementsAre("made-up weights, no data"));
    EXPECT_TRUE(info.m_isPilot);
    ASSERT_EQ(info.m_captions.size(), 3u);
    EXPECT_EQ(info.m_captions[1].m_text, "a person turns right and stops");
    EXPECT_EQ(info.m_captions[1].m_segment, "none/1");
    EXPECT_EQ(info.m_captionVectors.size(), 3 * MATCH_WIDTH);
}

TEST(GgmlMotionNetworkTest, StopsWithBothAmountsWhenMemoryIsShort) {
    const auto network = tinyNetwork({.m_threads = 1, .m_memoryLimit = 200'000});
    const auto seconds = network->likelySeconds(wordsOf("words_0.npy"));
    ASSERT_FALSE(seconds);
    EXPECT_EQ(seconds.error().m_code, ToolErrorCode::UNSUPPORTED);
    EXPECT_THAT(
        seconds.error().m_message,
        AllOf(HasSubstr("not enough memory"), HasSubstr("needs 2 MB"), HasSubstr("1 MB are free")));
}

TEST(GgmlMotionNetworkTest, NamesAMissingFile) {
    const auto network = GgmlMotionNetwork::create("nowhere/motion.gguf", std::nullopt);
    ASSERT_FALSE(network);
    EXPECT_EQ(network.error().m_code, ToolErrorCode::IO_FAILED);
    EXPECT_THAT(network.error().m_message, HasSubstr("nowhere/motion.gguf"));
}

/// The bytes of the tiny motion model, for tests that spoil them.
class DamagedModelTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::ifstream file(dataFile("tiny/tiny-motion.gguf"), std::ios::binary);
        m_bytes.assign(std::istreambuf_iterator<char>(file), {});
    }

    [[nodiscard]] Common::ToolError refusalOf(const std::string& bytes, const std::optional<std::string>& hash) {
        const std::filesystem::path path = m_folder.path() / "motion.gguf";
        std::ofstream(path, std::ios::binary) << bytes;
        const auto network = GgmlMotionNetwork::create(path, hash);
        EXPECT_FALSE(network);
        return network ? Common::ToolError{} : network.error();
    }

    /// The model's bytes with the first `old` made `changed`, which is as long.
    [[nodiscard]] std::string with(const std::string& old, const std::string& changed) const {
        std::string bytes = m_bytes;
        return bytes.replace(bytes.find(old), old.size(), changed);
    }

    std::string m_bytes;
    TemporaryFolder m_folder;
};

TEST_F(DamagedModelTest, IsRefusedWhenOneByteChanged) {
    const std::string hash = Common::sha256OfFile(dataFile("tiny/tiny-motion.gguf")).value();
    std::string changed = m_bytes;
    changed.back() ^= 1;
    EXPECT_THAT(refusalOf(changed, hash).m_message, AllOf(HasSubstr("damaged"), HasSubstr(hash)));
}

TEST_F(DamagedModelTest, IsRefusedWhenCutShortAnywhere) {
    for (const std::size_t kept : {std::size_t{0}, std::size_t{3}, std::size_t{20}, std::size_t{400}}) {
        EXPECT_THAT(refusalOf(m_bytes.substr(0, kept), std::nullopt).m_message, HasSubstr("not a GGUF file")) << kept;
    }
    EXPECT_THAT(refusalOf(m_bytes.substr(0, m_bytes.size() / 2), std::nullopt).m_message, HasSubstr("cut short"));
}

TEST_F(DamagedModelTest, IsRefusedWhenItLacksATensor) {
    const std::string bytes = with("local.scale", "local.wrong");
    EXPECT_THAT(refusalOf(bytes, std::nullopt).m_message, HasSubstr("local.scale"));
}

TEST_F(DamagedModelTest, IsRefusedWhenMadeForOtherFeatures) {
    const std::string key = "md.motion.feature_layout";
    std::string bytes = m_bytes;
    bytes[bytes.find(key) + key.size() + 4] = 7;
    EXPECT_THAT(
        refusalOf(bytes, std::nullopt).m_message,
        AllOf(HasSubstr("model tiny"), HasSubstr("layout 7"), HasSubstr("layout 2")));
}

TEST_F(DamagedModelTest, IsRefusedWhenItsLayersAreMissing) {
    const std::filesystem::path path = m_folder.path() / "motion.gguf";
    std::ofstream(path, std::ios::binary) << with("body.0.cross.k.weight", "body.0.cross.x.weight");
    const auto network = GgmlMotionNetwork::create(path, std::nullopt);
    ASSERT_TRUE(network);
    const auto seconds = network.value()->likelySeconds(wordsOf("words_0.npy"));
    ASSERT_FALSE(seconds);
    EXPECT_EQ(seconds.error().m_code, ToolErrorCode::INVALID_DATA);
    EXPECT_THAT(seconds.error().m_message, HasSubstr("body.0.cross.k.weight"));
}

}  // namespace
}  // namespace MakersDozen::Tools::MotionModel
