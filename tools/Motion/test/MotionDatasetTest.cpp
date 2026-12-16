#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <string>

#include "MakersDozen/Tools/Motion/MotionDataset.h"

namespace MakersDozen::Tools::Motion {
namespace {

Caption person(std::string text) {
    return Caption{std::move(text), CaptionAuthor::PERSON, "sagnik", true};
}

Caption model(std::string text, bool reviewed = true) {
    return Caption{std::move(text), CaptionAuthor::MODEL, "paraphraser-1", reviewed};
}

SegmentCaptions goodCaptions(std::string segment) {
    return SegmentCaptions{
        std::move(segment),
        {person("a person waves with their left hand"),
         model("someone lifts the left hand and waves"),
         model("waving using the left arm")}};
}

ManifestEntry entry(std::string segment, std::string take, std::optional<std::string> mirrorOf = std::nullopt) {
    ManifestEntry result;
    result.m_segment = std::move(segment);
    result.m_clipFile = "clips/" + result.m_segment + ".clip.json";
    result.m_featureFile = "features/" + result.m_segment + ".npy";
    result.m_provenance = ClipProvenance{"cmu", take, "CMU", "CMU Graphics Lab Motion Capture Database"};
    result.m_split = splitForTake("cmu", take);
    result.m_mirrorOf = std::move(mirrorOf);
    result.m_frames = 60;
    return result;
}

DatasetManifest twoSegments() {
    DatasetManifest manifest;
    manifest.m_featureWidth = 170;
    manifest.m_bones = {"root", "spine05"};
    manifest.m_entries = {entry("16_15_0", "16_15"), entry("16_15_0_mirror", "16_15", "16_15_0")};
    return manifest;
}

TEST(DatasetSplitTest, SplitsTakesAboutEightyFifteenFive) {
    std::array<std::size_t, 3> counts{};
    for (std::size_t subject = 1; subject <= 40; ++subject) {
        for (std::size_t trial = 1; trial <= 50; ++trial) {
            const std::string take = std::to_string(subject) + "_" + std::to_string(trial);
            ++counts[static_cast<std::size_t>(splitForTake("cmu", take))];
        }
    }
    EXPECT_NEAR(static_cast<double>(counts[0]) / 2000.0, 0.80, 0.03);
    EXPECT_NEAR(static_cast<double>(counts[1]) / 2000.0, 0.15, 0.03);
    EXPECT_NEAR(static_cast<double>(counts[2]) / 2000.0, 0.05, 0.02);
}

TEST(DatasetSplitTest, ATakeAlwaysLandsInTheSameSet) {
    EXPECT_EQ(splitForTake("cmu", "16_15"), splitForTake("cmu", "16_15"));
    EXPECT_EQ(datasetSplitName(DatasetSplit::VALIDATION), "validation");
}

TEST(CaptionTest, MirroringSwapsLeftAndRightAsWholeWords) {
    EXPECT_EQ(
        mirrorCaption("Left foot forward, then the RIGHT; turns right-left. Leftover bright"),
        "Right foot forward, then the LEFT; turns left-right. Leftover bright");
}

TEST(CaptionTest, GoodCaptionsHaveNoProblems) {
    EXPECT_TRUE(captionProblems(goodCaptions("a")).empty());
}

TEST(CaptionTest, NamesEachProblem) {
    EXPECT_EQ(captionProblems(SegmentCaptions{"a", {person("waves"), model("waves hi")}}).size(), 1u);
    EXPECT_EQ(captionProblems(SegmentCaptions{"a", {model("x"), model("y"), model("z")}}).size(), 1u);
    EXPECT_EQ(captionProblems(SegmentCaptions{"a", {person("x"), model("y", false), model(" ")}}).size(), 2u);
}

TEST(CaptionTest, CaptionsRoundTripThroughJson) {
    const auto parsed = parseCaptionsJson(writeCaptionsJson({goodCaptions("16_15_0")}));
    ASSERT_TRUE(parsed) << parsed.error().m_message;
    ASSERT_EQ(parsed.value().size(), 1u);
    EXPECT_EQ(parsed.value()[0].m_segment, "16_15_0");
    ASSERT_EQ(parsed.value()[0].m_captions.size(), 3u);
    EXPECT_EQ(parsed.value()[0].m_captions[1].m_author, CaptionAuthor::MODEL);
    EXPECT_EQ(parsed.value()[0].m_captions[1].m_by, "paraphraser-1");
}

TEST(CaptionTest, RefusesAnUnknownAuthor) {
    const auto parsed = parseCaptionsJson(
        R"({"formatVersion": 1, "segments": {"a": [{"text": "x", "author": "robot", "by": "r", "reviewed": true}]}})");
    ASSERT_FALSE(parsed);
    EXPECT_NE(parsed.error().m_message.find("captions.segments.a[0].author"), std::string::npos);
}

TEST(ManifestTest, RoundTripsThroughJson) {
    DatasetManifest manifest = twoSegments();
    ASSERT_TRUE(attachCaptions(manifest, {goodCaptions("16_15_0")}).empty());
    const auto parsed = parseManifestJson(writeManifestJson(manifest));
    ASSERT_TRUE(parsed) << parsed.error().m_message;
    EXPECT_EQ(parsed.value().m_featureWidth, 170u);
    EXPECT_EQ(parsed.value().m_bones, manifest.m_bones);
    ASSERT_EQ(parsed.value().m_entries.size(), 2u);
    const ManifestEntry& mirror = parsed.value().m_entries[1];
    EXPECT_EQ(mirror.m_mirrorOf.value_or(""), "16_15_0");
    EXPECT_EQ(mirror.m_provenance.m_licence, "CMU");
    EXPECT_EQ(mirror.m_split, splitForTake("cmu", "16_15"));
    EXPECT_EQ(mirror.m_captions[0].m_text, "a person waves with their right hand");
}

TEST(ManifestTest, ReportsSegmentsWithoutCaptions) {
    DatasetManifest manifest = twoSegments();
    const auto missing = attachCaptions(manifest, {});
    EXPECT_EQ(missing, (std::vector<std::string>{"16_15_0", "16_15_0_mirror"}));
}

TEST(ManifestTest, ASegmentListedWithNoCaptionsStillNeedsThem) {
    DatasetManifest manifest = twoSegments();
    const auto missing = attachCaptions(manifest, {SegmentCaptions{"16_15_0", {}}});
    EXPECT_EQ(missing, (std::vector<std::string>{"16_15_0", "16_15_0_mirror"}));
}

TEST(ManifestTest, ACompleteManifestHasNoProblems) {
    DatasetManifest manifest = twoSegments();
    ASSERT_TRUE(attachCaptions(manifest, {goodCaptions("16_15_0")}).empty());
    EXPECT_TRUE(manifestProblems(manifest).empty());
}

TEST(ManifestTest, NamesSegmentsThatLeakAcrossSetsOrLackAMirrorOrLicence) {
    DatasetManifest manifest = twoSegments();
    ASSERT_TRUE(attachCaptions(manifest, {goodCaptions("16_15_0")}).empty());
    manifest.m_entries[1].m_split =
        manifest.m_entries[0].m_split == DatasetSplit::TEST ? DatasetSplit::TRAINING : DatasetSplit::TEST;
    manifest.m_entries.push_back(entry("02_01_0", "02_01"));
    manifest.m_entries.back().m_captions = goodCaptions("02_01_0").m_captions;
    manifest.m_entries.back().m_provenance.m_licence.clear();
    const auto problems = manifestProblems(manifest);
    ASSERT_EQ(problems.size(), 3u);
    EXPECT_TRUE(
        std::ranges::any_of(problems, [](const std::string& p) { return p.find("another set") != std::string::npos; }));
    EXPECT_TRUE(
        std::ranges::any_of(problems, [](const std::string& p) { return p.find("no mirror") != std::string::npos; }));
    EXPECT_TRUE(
        std::ranges::any_of(problems, [](const std::string& p) { return p.find("no licence") != std::string::npos; }));
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
