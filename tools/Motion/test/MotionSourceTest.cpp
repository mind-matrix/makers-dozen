#include <gtest/gtest.h>

#include <filesystem>
#include <string>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/MotionSource.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::ToolErrorCode;
using Test::expectNear;

constexpr std::string_view MINIMAL = R"({"formatVersion": 2, "id": "s", "licence": "CC0-1.0", "terms": "release",
    "format": "bvh", "metresPerUnit": 0.01, "up": "+z", "forward": "-y", "bones": {"root": "Hips"}})";

TEST(MotionSourceTest, ReadsAMinimalSource) {
    const auto source = parseMotionSource(MINIMAL);
    ASSERT_TRUE(source) << source.error().m_message;
    EXPECT_EQ(source.value().m_format, TakeFormat::BVH);
    EXPECT_DOUBLE_EQ(source.value().m_metresPerUnit, 0.01);
    ASSERT_EQ(source.value().m_bones.size(), 1u);
    EXPECT_EQ(source.value().m_bones[0].m_target, "root");
    EXPECT_EQ(source.value().m_bones[0].m_source, "Hips");
    // Z up and -Y forward: the source's +Z is glTF's +Y and its -Y is glTF's +Z.
    expectNear(source.value().m_toGltf * Common::Vec3d{0.0, 0.0, 1.0}, {0.0, 1.0, 0.0});
    expectNear(source.value().m_toGltf * Common::Vec3d{0.0, -1.0, 0.0}, {0.0, 0.0, 1.0});
    expectNear(source.value().m_toGltf * Common::Vec3d{1.0, 0.0, 0.0}, {1.0, 0.0, 0.0});
}

TEST(MotionSourceTest, ReadsABoneWithAnAim) {
    std::string text(MINIMAL);
    text.replace(
        text.find(R"("root": "Hips")"), 14, R"("root": "Hips", "spine05": {"source": "Spine", "aim": "spine01"})");
    const auto source = parseMotionSource(text);
    ASSERT_TRUE(source) << source.error().m_message;
    ASSERT_EQ(source.value().m_bones.size(), 2u);
    EXPECT_EQ(source.value().m_bones[1].m_aim.value_or(""), "spine01");
}

/// The minimal source with `fields` added.
MotionSource sourceWith(const std::string& fields) {
    std::string text(MINIMAL);
    text.insert(text.find("\"id\""), fields + ", ");
    const auto source = parseMotionSource(text);
    EXPECT_TRUE(source) << source.error().m_message;
    return source ? source.value() : MotionSource{};
}

TEST(MotionSourceTest, ReadsTheStretchesToKeepOfEachTake) {
    const MotionSource source = sourceWith(R"("cuts": {"walk": [[10, 20], [30, 45]]})");
    ASSERT_EQ(source.m_cuts.size(), 1u);
    const auto& stretches = source.m_cuts.at("walk");
    ASSERT_EQ(stretches.size(), 2u);
    EXPECT_EQ(stretches[1].m_first, 30u);
    EXPECT_EQ(stretches[1].m_last, 45u);
}

TEST(MotionSourceTest, NamesWhyATakeIsLeftOutAndWhatIsDoneInOne) {
    const MotionSource source = sourceWith(
        R"("exclude": [{"takes": "*_chair_*", "reason": "a chair"}, {"takes": "22_*", "reason": "a partner"}],
           "actions": [{"takes": "*_walk*", "action": "walk"}, {"takes": "*", "action": "other"}])");
    EXPECT_EQ(exclusionReason(source, "m_sit_chair_idle"), "a chair");
    EXPECT_EQ(exclusionReason(source, "22_01"), "a partner");
    EXPECT_EQ(exclusionReason(source, "122_01"), std::nullopt);
    EXPECT_EQ(takeAction(source, "f_walk_slow"), "walk");
    EXPECT_EQ(takeAction(source, "f_wave"), "other");
    EXPECT_EQ(takeAction(sourceWith(R"("name": "n")"), "f_wave"), "unnamed");
}

TEST(MotionSourceTest, KnowsTheTakesThatLoop) {
    const MotionSource source = sourceWith(R"("loops": ["*_walk_slow", "run"])");
    EXPECT_TRUE(isLoop(source, "f_walk_slow"));
    EXPECT_TRUE(isLoop(source, "run"));
    EXPECT_FALSE(isLoop(source, "f_walk_slow_start"));
}

TEST(MotionSourceTest, NamesATakeAfterTheFoldersItsSourceCounts) {
    const std::filesystem::path path = "/data/s3/left/take.bvh";
    EXPECT_EQ(takeName(sourceWith(R"("name": "n")"), path), "take");
    EXPECT_EQ(takeName(sourceWith(R"("nameFolders": 2)"), path), "s3_left_take");
}

TEST(MotionSourceTest, FindsTheStyleInATakesName) {
    EXPECT_EQ(takeStyle(sourceWith(R"("styleEnds": "_")"), "Aeroplane_FW"), "Aeroplane");
    EXPECT_EQ(takeStyle(sourceWith(R"("name": "n")"), "Aeroplane_FW"), std::nullopt);
}

TEST(MotionSourceTest, FindsThePerformerInATakesName) {
    EXPECT_EQ(takePerformer(sourceWith(R"("performerEnds": "_")"), "s3_left_take"), "s3");
    EXPECT_EQ(takePerformer(sourceWith(R"("name": "n")"), "s3_left_take"), std::nullopt);
}

struct RefusedSource {
    std::string m_from;
    std::string m_to;
    std::string m_field;
};

class MotionSourceRefusalTest : public ::testing::TestWithParam<RefusedSource> {};

TEST_P(MotionSourceRefusalTest, NamesTheFieldThatIsWrong) {
    std::string text(MINIMAL);
    const auto at = text.find(GetParam().m_from);
    ASSERT_NE(at, std::string::npos);
    text.replace(at, GetParam().m_from.size(), GetParam().m_to);
    const auto source = parseMotionSource(text);
    ASSERT_FALSE(source);
    EXPECT_EQ(source.error().m_code, ToolErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(source.error().m_message.rfind(GetParam().m_field, 0), 0u) << source.error().m_message;
}

INSTANTIATE_TEST_SUITE_P(
    Fields,
    MotionSourceRefusalTest,
    ::testing::Values(
        RefusedSource{R"("formatVersion": 2)", R"("formatVersion": 1)", "formatVersion"},
        RefusedSource{R"("id": "s")", R"("id": "a b")", "id"},
        RefusedSource{R"("licence": "CC0-1.0")", R"("licence": "")", "licence"},
        RefusedSource{R"("format": "bvh")", R"("format": "c3d")", "format"},
        RefusedSource{R"("terms": "release")", R"("terms": "free")", "terms"},
        RefusedSource{R"("id": "s")", R"("id": "s", "cuts": {"walk": [[9, 3]]})", "cuts.walk"},
        RefusedSource{R"("id": "s")", R"("id": "s", "cuts": {"walk": []})", "cuts.walk"},
        RefusedSource{R"("id": "s")", R"("id": "s", "exclude": [{"takes": "a"}])", "exclude"},
        RefusedSource{R"("id": "s")", R"("id": "s", "actions": [{"takes": "a", "reason": "b"}])", "actions"},
        RefusedSource{R"("id": "s")", R"("id": "s", "loops": "walk")", "loops"},
        RefusedSource{R"("root": "Hips")", R"("root": {"source": "Hips", "rest": "flat"})", "bones.root.rest"},
        RefusedSource{R"("id": "s")", R"("id": "s", "calibrated": 1)", "calibrated"},
        RefusedSource{R"("id": "s")", R"("id": "s", "restTake": "idle")", "restTake"},
        RefusedSource{R"("id": "s")", R"("id": "s", "nameFolders": -1)", "nameFolders"},
        RefusedSource{R"("id": "s")", R"("id": "s", "styleEnds": "")", "styleEnds"},
        RefusedSource{R"("format": "bvh")", R"("format": "asf-amc")", "frameSeconds"},
        RefusedSource{R"("metresPerUnit": 0.01)", R"("metresPerUnit": 0)", "metresPerUnit"},
        RefusedSource{R"("forward": "-y")", R"("forward": "+z")", "up and forward"},
        RefusedSource{R"("forward": "-y")", R"("forward": "y")", "up and forward"},
        RefusedSource{R"("bones": {"root": "Hips"})", R"("bones": {})", "bones"},
        RefusedSource{R"("root": "Hips")", R"("root": 3)", "bones.root"},
        RefusedSource{R"("root": "Hips")", R"("root": {"source": "Hips", "twist": 1})", "bones.root.twist"},
        RefusedSource{R"("id": "s")", R"("id": "s", "colour": "red")", "colour"}));

TEST(MotionSourceTest, TheCmuSourceMapsOntoTheCanonicalSkeleton) {
    const auto text = Common::readFileText(std::filesystem::path(MD_TEST_MOTION_SOURCES) / "cmu.source.json");
    ASSERT_TRUE(text) << text.error().m_message;
    const auto source = parseMotionSource(text.value());
    ASSERT_TRUE(source) << source.error().m_message;
    EXPECT_EQ(source.value().m_format, TakeFormat::ASF_AMC);
    EXPECT_NEAR(source.value().m_frameSeconds.value_or(0.0), 1.0 / 120.0, 1e-12);
    auto model = Character::AnnyModel::create(MD_TEST_ANNY_MODEL);
    ASSERT_TRUE(model) << model.error().m_message;
    const auto canonical = canonicalSkeleton(*model.value());
    ASSERT_TRUE(canonical) << canonical.error().m_message;
    for (const BoneMapEntry& entry : source.value().m_bones) {
        EXPECT_TRUE(findBone(canonical.value(), entry.m_target).has_value()) << entry.m_target;
        if (entry.m_aim) {
            EXPECT_TRUE(findBone(canonical.value(), *entry.m_aim).has_value()) << *entry.m_aim;
        }
    }
    EXPECT_EQ(source.value().m_bones.size(), 23u);
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
