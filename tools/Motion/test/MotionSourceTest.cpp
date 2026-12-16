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

constexpr std::string_view MINIMAL = R"({"formatVersion": 1, "id": "s", "licence": "CC0-1.0", "format": "bvh",
    "metresPerUnit": 0.01, "up": "+z", "forward": "-y", "bones": {"root": "Hips"}})";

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
        RefusedSource{R"("formatVersion": 1)", R"("formatVersion": 2)", "formatVersion"},
        RefusedSource{R"("id": "s")", R"("id": "a b")", "id"},
        RefusedSource{R"("licence": "CC0-1.0")", R"("licence": "")", "licence"},
        RefusedSource{R"("format": "bvh")", R"("format": "fbx")", "format"},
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
