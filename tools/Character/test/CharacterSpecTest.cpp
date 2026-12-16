#include <gtest/gtest.h>

#include <string>

#include "MakersDozen/Tools/Character/CharacterSpec.h"

namespace MakersDozen::Tools::Character {
namespace {

using Common::ToolErrorCode;

TEST(CharacterSpecTest, MinimalSpecTakesTheDefaultsOfAnNpc) {
    const auto spec = parseCharacterSpec(R"({"formatVersion": 1, "name": "walker"})");
    ASSERT_TRUE(spec) << spec.error().m_message;
    EXPECT_EQ(spec.value().m_name, "walker");
    EXPECT_EQ(spec.value().m_role, CharacterRole::NPC);
    EXPECT_EQ(spec.value().m_rig, RigProfile::STANDARD);
    EXPECT_EQ(spec.value().m_lod.m_lod0Triangles, 4000u);
    EXPECT_EQ(spec.value().m_lod.m_levels, 2u);
    EXPECT_DOUBLE_EQ(spec.value().m_lod.m_ratio, 0.375);
    EXPECT_EQ(spec.value().m_textureSize, 512u);
    EXPECT_DOUBLE_EQ(spec.value().m_phenotype.m_age, 0.5);
    EXPECT_FALSE(spec.value().m_skin.m_wrinkles.has_value());
    EXPECT_TRUE(spec.value().m_clothing.empty());
    EXPECT_TRUE(spec.value().m_clips.empty());
}

TEST(CharacterSpecTest, HeroGetsTheLargerBudgets) {
    const auto spec = parseCharacterSpec(R"({"formatVersion": 1, "name": "lead", "role": "hero"})");
    ASSERT_TRUE(spec);
    EXPECT_EQ(spec.value().m_lod.m_lod0Triangles, 8000u);
    EXPECT_EQ(spec.value().m_textureSize, 1024u);
}

TEST(CharacterSpecTest, ReadsEveryField) {
    const auto spec = parseCharacterSpec(R"({
        "formatVersion": 1,
        "name": "grandma_01",
        "role": "npc",
        "body": {"phenotype": {"gender": 0.1, "age": 0.95, "weight": 0.6, "african": 0.0, "asian": 1.0,
                               "caucasian": 0.0}},
        "rig": "light",
        "skin": {"melanin": 0.4, "hemoglobin": 0.3, "roughness": 0.6, "pores": 0.2, "wrinkles": 0.9,
                 "decals": [{"image": "mole.png", "center": [0.25, 0.75], "size": [0.02, 0.03], "opacity": 0.8}]},
        "clothing": ["cardigan", "skirt"],
        "lod": {"lod0Triangles": 3000, "levels": 3, "ratio": 0.5},
        "ragdoll": {"profile": "reduced", "limits": "auto"},
        "textureSize": 256,
        "clips": ["motion/walk.clip.json", "motion/idle.clip.json"]
    })");
    ASSERT_TRUE(spec) << spec.error().m_message;
    const CharacterSpec& value = spec.value();
    EXPECT_DOUBLE_EQ(value.m_phenotype.m_age, 0.95);
    EXPECT_DOUBLE_EQ(value.m_phenotype.m_asian, 1.0);
    EXPECT_DOUBLE_EQ(value.m_phenotype.m_muscle, 0.5);
    EXPECT_EQ(value.m_rig, RigProfile::LIGHT);
    EXPECT_DOUBLE_EQ(value.m_skin.m_melanin, 0.4);
    EXPECT_DOUBLE_EQ(value.m_skin.m_wrinkles.value_or(-1.0), 0.9);
    ASSERT_EQ(value.m_skin.m_decals.size(), 1u);
    EXPECT_EQ(value.m_skin.m_decals[0].m_image, "mole.png");
    EXPECT_DOUBLE_EQ(value.m_skin.m_decals[0].m_center[1], 0.75);
    EXPECT_EQ(value.m_clothing, (std::vector<std::string>{"cardigan", "skirt"}));
    EXPECT_EQ(value.m_clips, (std::vector<std::string>{"motion/walk.clip.json", "motion/idle.clip.json"}));
    EXPECT_EQ(value.m_lod.m_lod0Triangles, 3000u);
    EXPECT_EQ(value.m_lod.m_levels, 3u);
    EXPECT_EQ(value.m_ragdoll.m_profile, RagdollProfile::REDUCED);
    EXPECT_EQ(resolvedJointLimits(value), JointLimitStyle::ELDERLY);
    EXPECT_EQ(value.m_textureSize, 256u);
}

TEST(CharacterSpecTest, AutoLimitsAreDefaultForAnAdult) {
    const auto spec = parseCharacterSpec(R"({"formatVersion": 1, "name": "a", "body": {"phenotype": {"age": 0.5}}})");
    ASSERT_TRUE(spec);
    EXPECT_EQ(resolvedJointLimits(spec.value()), JointLimitStyle::DEFAULT);
}

struct RefusedSpec {
    const char* m_text;
    const char* m_field;
};

class CharacterSpecRefusalTest : public ::testing::TestWithParam<RefusedSpec> {};

TEST_P(CharacterSpecRefusalTest, NamesTheWrongField) {
    const auto spec = parseCharacterSpec(GetParam().m_text);
    ASSERT_FALSE(spec);
    EXPECT_EQ(spec.error().m_code, ToolErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(spec.error().m_message.rfind(GetParam().m_field, 0), 0u) << spec.error().m_message;
}

INSTANTIATE_TEST_SUITE_P(
    Refusals,
    CharacterSpecRefusalTest,
    ::testing::Values(
        RefusedSpec{R"({"name": "a"})", "spec.formatVersion"},
        RefusedSpec{R"({"formatVersion": 2, "name": "a"})", "spec.formatVersion"},
        RefusedSpec{R"({"formatVersion": 1})", "spec.name"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a b"})", "spec.name"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "colour": 1})", "spec.colour"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "role": "boss"})", "spec.role"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "body": {"phenotype": {"age": 3}}})", "body.phenotype.age"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "body": {"phenotype": {"agee": 1}}})", "body.phenotype.agee"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "skin": {"melanin": "dark"}})", "skin.melanin"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "skin": {"decals": [{"size": [0.1, 0.1]}]}})",
            "skin.decals[0].image"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "clothing": ["hat", "hat"]})", "clothing[1]"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "lod": {"ratio": 0.99}})", "lod.ratio"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "lod": {"levels": 1.5}})", "lod.levels"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "ragdoll": {"profile": "tiny"}})", "ragdoll.profile"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "textureSize": 300})", "spec.textureSize"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "clips": "walk.clip.json"})", "clips"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "clips": ["walk.clip.json", ""]})", "clips[1]"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "clips": ["a.clip.json", "a.clip.json"]})", "clips[1]"}));

TEST(CharacterSpecTest, RefusesTextThatIsNotJson) {
    const auto spec = parseCharacterSpec("{not json");
    ASSERT_FALSE(spec);
    EXPECT_EQ(spec.error().m_code, ToolErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(spec.error().m_message.rfind("the spec is not valid JSON", 0), 0u) << spec.error().m_message;
}

}  // namespace
}  // namespace MakersDozen::Tools::Character
