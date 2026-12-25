#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <string>

#include "MakersDozen/Tools/Motion/MotionDataset.h"

namespace MakersDozen::Tools::Motion {
namespace {

Caption person(std::string text) {
    return Caption{std::move(text), CaptionAuthor::PERSON, "sagnik", true, std::nullopt};
}

Caption model(std::string text, bool reviewed = true) {
    return Caption{std::move(text), CaptionAuthor::MODEL, "paraphraser-1", reviewed, std::nullopt};
}

Caption rewrite(std::string text, std::string of) {
    return Caption{std::move(text), CaptionAuthor::MODEL, "paraphraser-1", false, std::move(of)};
}

SegmentCaptions goodCaptions(std::string segment) {
    return SegmentCaptions{
        std::move(segment),
        {person("a person waves with their left hand"),
         model("someone lifts the left hand and waves"),
         rewrite("waving using the left arm", "a person waves with their left hand")}};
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
    manifest.m_featureWidth = 252;
    manifest.m_bones = {"root", "spine05"};
    manifest.m_sources = {ManifestSource{"cmu", "CMU", "CMU Graphics Lab", SourceTerms::RELEASE}};
    manifest.m_takes = {ManifestTake{"cmu", "16_15", "walk", 20.0, {LostTime{"glitch", 5.0}}}};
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

TEST(CaptionTest, MirroringTurnsAClockwiseCircleTheOtherWay) {
    EXPECT_EQ(mirrorCaption("walks clockwise"), "walks counterclockwise");
    EXPECT_EQ(mirrorCaption("a counter-clockwise circle, not anticlockwise"), "a clockwise circle, not clockwise");
}

TEST(CaptionTest, GoodCaptionsHaveNoProblems) {
    EXPECT_TRUE(captionProblems(goodCaptions("a")).empty());
}

struct FlawedCaptions {
    std::string m_name;
    std::vector<Caption> m_captions;
    std::string m_problem;
};

class CaptionProblemTest : public ::testing::TestWithParam<FlawedCaptions> {};

TEST_P(CaptionProblemTest, IsNamedAndIsTheOnlyOne) {
    EXPECT_THAT(
        captionProblems(SegmentCaptions{"a", GetParam().m_captions}), ::testing::ElementsAre(GetParam().m_problem));
}

INSTANTIATE_TEST_SUITE_P(
    Rules,
    CaptionProblemTest,
    ::testing::Values(
        FlawedCaptions{"TooFew", {person("waves"), model("waves hi")}, "a has 2 captions and needs 3"},
        FlawedCaptions{"Empty", {person("x"), model("y"), model(" ")}, "a caption 3 is empty"},
        FlawedCaptions{
            "UnapprovedDraft",
            {person("x"), model("y", false), model("z")},
            "a caption 2 is a model's, and no person has approved it"},
        FlawedCaptions{
            "UnapprovedTemplate",
            {person("x"), model("y"), Caption{"z", CaptionAuthor::TEMPLATE, "phrases", false, std::nullopt}},
            "a caption 3 comes from a template, and no person has approved it"},
        FlawedCaptions{
            "RewriteOfNothing",
            {person("x"), model("y"), rewrite("z", "w")},
            "a caption 3 rewrites a caption no person has approved"}),
    [](const auto& flawed) { return flawed.param.m_name; });

TEST(CaptionTest, RewritesOfADraftNoPersonApprovedAreAllRefused) {
    const SegmentCaptions captions{"a", {model("x", false), rewrite("y", "x"), rewrite("z", "x")}};
    EXPECT_THAT(
        captionProblems(captions),
        ::testing::ElementsAre(
            "a has no caption a person has approved",
            "a caption 1 is a model's, and no person has approved it",
            "a caption 2 rewrites a caption no person has approved",
            "a caption 3 rewrites a caption no person has approved"));
}

TEST(CaptionTest, ATemplateOfApprovedPhrasesNeedsNoOtherCaptionByAPerson) {
    const Caption joined{"a person walks like a robot", CaptionAuthor::TEMPLATE, "sagnik", true, std::nullopt};
    const SegmentCaptions captions{
        "a", {joined, rewrite("walk like a robot", joined.m_text), rewrite("robot walk", joined.m_text)}};
    EXPECT_TRUE(captionProblems(captions).empty());
}

TEST(CaptionTest, CaptionsRoundTripThroughJson) {
    const auto parsed = parseCaptionsJson(writeCaptionsJson({goodCaptions("16_15_0")}));
    ASSERT_TRUE(parsed) << parsed.error().m_message;
    ASSERT_EQ(parsed.value().size(), 1u);
    EXPECT_EQ(parsed.value()[0].m_segment, "16_15_0");
    ASSERT_EQ(parsed.value()[0].m_captions.size(), 3u);
    EXPECT_EQ(parsed.value()[0].m_captions[1].m_author, CaptionAuthor::MODEL);
    EXPECT_EQ(parsed.value()[0].m_captions[1].m_by, "paraphraser-1");
    EXPECT_EQ(parsed.value()[0].m_captions[1].m_rewrites, std::nullopt);
    EXPECT_FALSE(parsed.value()[0].m_captions[2].m_reviewed);
    EXPECT_EQ(parsed.value()[0].m_captions[2].m_rewrites, "a person waves with their left hand");
}

TEST(CaptionTest, RefusesAnUnknownAuthor) {
    const auto parsed = parseCaptionsJson(
        R"({"formatVersion": 2, "segments": {"a": [{"text": "x", "author": "robot", "by": "r", "reviewed": true}]}})");
    ASSERT_FALSE(parsed);
    EXPECT_NE(parsed.error().m_message.find("captions.segments.a[0].author"), std::string::npos);
}

TEST(ManifestTest, RoundTripsThroughJson) {
    DatasetManifest manifest = twoSegments();
    manifest.m_entries[1].m_performer = "16";
    manifest.m_entries[1].m_style = "old";
    ASSERT_TRUE(attachCaptions(manifest, {goodCaptions("16_15_0")}).empty());
    const auto parsed = parseManifestJson(writeManifestJson(manifest));
    ASSERT_TRUE(parsed) << parsed.error().m_message;
    EXPECT_EQ(parsed.value().m_featureWidth, 252u);
    EXPECT_EQ(parsed.value().m_bones, manifest.m_bones);
    ASSERT_EQ(parsed.value().m_entries.size(), 2u);
    const ManifestEntry& mirror = parsed.value().m_entries[1];
    EXPECT_EQ(mirror.m_mirrorOf.value_or(""), "16_15_0");
    EXPECT_EQ(mirror.m_provenance.m_licence, "CMU");
    EXPECT_EQ(mirror.m_split, splitForTake("cmu", "16_15"));
    EXPECT_EQ(mirror.m_captions[0].m_text, "a person waves with their right hand");
    EXPECT_EQ(mirror.m_captions[2].m_rewrites, "a person waves with their right hand");
    EXPECT_EQ(mirror.m_performer, "16");
    EXPECT_EQ(mirror.m_style, "old");
    ASSERT_EQ(parsed.value().m_sources.size(), 1u);
    EXPECT_EQ(parsed.value().m_sources[0].m_terms, SourceTerms::RELEASE);
    ASSERT_EQ(parsed.value().m_takes.size(), 1u);
    EXPECT_EQ(parsed.value().m_takes[0].m_action, "walk");
    EXPECT_DOUBLE_EQ(parsed.value().m_takes[0].m_lost.at(0).m_seconds, 5.0);
}

TEST(ManifestTest, AnEarlierVersionHasToBePreparedAgain) {
    std::string text = writeManifestJson(twoSegments());
    text.replace(text.find("\"formatVersion\": 2"), 18, "\"formatVersion\": 1");
    const auto parsed = parseManifestJson(text);
    ASSERT_FALSE(parsed);
    EXPECT_NE(parsed.error().m_message.find("run md motion prepare"), std::string::npos) << parsed.error().m_message;
}

TEST(ManifestTest, RefusesFeaturesOfAnotherLayout) {
    std::string text = writeManifestJson(twoSegments());
    text.replace(text.find("\"featureLayout\": 2"), 18, "\"featureLayout\": 1");
    const auto parsed = parseManifestJson(text);
    ASSERT_FALSE(parsed);
    EXPECT_NE(parsed.error().m_message.find("featureLayout"), std::string::npos) << parsed.error().m_message;
}

TEST(ManifestTest, ADemonstrationSourceIsNotForTraining) {
    DatasetManifest manifest = twoSegments();
    ASSERT_TRUE(attachCaptions(manifest, {goodCaptions("16_15_0")}).empty());
    manifest.m_sources[0].m_terms = SourceTerms::DEMO;
    EXPECT_THAT(manifestProblems(manifest), ::testing::ElementsAre("source cmu is for demonstrations only"));
    manifest.m_sources[0].m_terms = SourceTerms::PENDING;
    EXPECT_TRUE(manifestProblems(manifest).empty());
}

TEST(ManifestTest, ASegmentOfASourceTheManifestDoesNotListIsNamed) {
    DatasetManifest manifest = twoSegments();
    ASSERT_TRUE(attachCaptions(manifest, {goodCaptions("16_15_0")}).empty());
    manifest.m_sources.clear();
    EXPECT_THAT(
        manifestProblems(manifest),
        ::testing::ElementsAre(
            "16_15_0 comes from cmu, which the manifest does not list",
            "16_15_0_mirror comes from cmu, which the manifest does not list"));
}

TEST(ManifestTest, APerformerInTwoSetsIsNamed) {
    DatasetManifest manifest = twoSegments();
    manifest.m_entries.push_back(entry("s1_b_0", "s1_b"));
    manifest.m_entries.push_back(entry("s1_b_0_mirror", "s1_b", "s1_b_0"));
    ASSERT_TRUE(attachCaptions(manifest, {goodCaptions("16_15_0"), goodCaptions("s1_b_0")}).empty());
    for (ManifestEntry& segment : manifest.m_entries) {
        segment.m_performer = "s1";
    }
    manifest.m_entries[0].m_split = manifest.m_entries[1].m_split = DatasetSplit::TRAINING;
    manifest.m_entries[2].m_split = manifest.m_entries[3].m_split = DatasetSplit::TEST;
    EXPECT_THAT(
        manifestProblems(manifest),
        ::testing::ElementsAre(
            "s1_b_0 is in another set than the rest of performer cmu/s1",
            "s1_b_0_mirror is in another set than the rest of performer cmu/s1"));
}

TEST(ManifestTest, TheAuditAddsUpHoursBySourceReasonAndAction) {
    DatasetManifest manifest;
    manifest.m_takes = {
        ManifestTake{"cmu", "1", "walk", 7200.0, {LostTime{"glitch", 1800.0}}},
        ManifestTake{"cmu", "2", "walk", 3600.0, {LostTime{"glitch", 1800.0}, LostTime{"too short", 360.0}}},
        ManifestTake{"cmu", "3", "run", 1800.0, {}},
        ManifestTake{"rocketbox", "a", "idle", 360.0, {}}};
    EXPECT_THAT(
        hoursAudit(manifest),
        ::testing::ElementsAre(
            "cmu: 3 takes, 3.50 h read, 2.40 h kept",
            "cmu lost to glitch: 1.00 h",
            "cmu lost to too short: 0.10 h",
            "cmu kept of run: 0.50 h",
            "cmu kept of walk: 1.90 h",
            "rocketbox: 1 takes, 0.10 h read, 0.10 h kept",
            "rocketbox kept of idle: 0.10 h"));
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
