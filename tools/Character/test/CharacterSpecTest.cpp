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
    EXPECT_DOUBLE_EQ(spec.value().m_shading.m_skinScattering, 0.0);
    EXPECT_FALSE(spec.value().m_shading.m_hairStrands);
    EXPECT_FALSE(spec.value().m_shading.m_clothWeave);
}

TEST(CharacterSpecTest, ReadsHowSurfacesAreShaded) {
    const auto spec = parseCharacterSpec(R"({"formatVersion": 1, "name": "a",
        "shading": {"skinScattering": 0.8, "hairStrands": true, "clothWeave": true}})");
    ASSERT_TRUE(spec) << spec.error().m_message;
    EXPECT_DOUBLE_EQ(spec.value().m_shading.m_skinScattering, 0.8);
    EXPECT_TRUE(spec.value().m_shading.m_hairStrands);
    EXPECT_TRUE(spec.value().m_shading.m_clothWeave);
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
        "skin": {"melanin": 0.4, "hemoglobin": 0.3, "roughness": 0.6, "pores": 0.2, "mottling": 0.7, "wrinkles": 0.9,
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
    EXPECT_DOUBLE_EQ(value.m_skin.m_mottling, 0.7);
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

TEST(CharacterSpecTest, ReadsTheCreatorsChoices) {
    const auto spec = parseCharacterSpec(R"({
        "formatVersion": 1,
        "name": "kit",
        "body": {"phenotype": {"height": 0.7, "age": 0.75}},
        "creator": {
            "shape": ["height", {"name": "age", "range": [0.5, 1.0]}],
            "skinTints": [{"name": "light", "melanin": 0.1, "hemoglobin": 0.6},
                          {"name": "deep", "label": "Deep brown", "melanin": 0.9}],
            "outfits": [{"name": "casual", "label": "Casual", "clothing": ["tshirt", "trousers"],
                         "colours": {"tshirt": [0.8, 0.2, 0.1]}},
                        {"name": "bare"}],
            "hairStyles": [{"name": "bob", "label": "Bob", "clothing": ["bob02", "eyebrow001"]}, {"name": "bald"}]
        }
    })");
    ASSERT_TRUE(spec) << spec.error().m_message;
    ASSERT_TRUE(spec.value().m_creator.has_value());
    const CreatorSpec& creator = *spec.value().m_creator;
    EXPECT_EQ(
        creator.m_shape,
        (std::vector<ShapeParameterSpec>{
            {.m_name = "height", .m_range = {0.0, 1.0}}, {.m_name = "age", .m_range = {0.5, 1.0}}}));
    ASSERT_EQ(creator.m_skinTints.size(), 2u);
    EXPECT_EQ(creator.m_skinTints[0].m_label, "light");
    EXPECT_DOUBLE_EQ(creator.m_skinTints[0].m_melanin, 0.1);
    EXPECT_DOUBLE_EQ(creator.m_skinTints[0].m_hemoglobin, 0.6);
    EXPECT_EQ(creator.m_skinTints[1].m_label, "Deep brown");
    EXPECT_DOUBLE_EQ(creator.m_skinTints[1].m_hemoglobin, 0.5);
    ASSERT_EQ(creator.m_outfits.size(), 2u);
    EXPECT_EQ(creator.m_outfits[0].m_clothing, (std::vector<std::string>{"tshirt", "trousers"}));
    ASSERT_EQ(creator.m_outfits[0].m_colours.count("tshirt"), 1u);
    EXPECT_DOUBLE_EQ(creator.m_outfits[0].m_colours.at("tshirt")[0], 0.8);
    EXPECT_TRUE(creator.m_outfits[1].m_clothing.empty());
    EXPECT_EQ(creator.m_outfits[1].m_label, "bare");
    ASSERT_EQ(creator.m_hairStyles.size(), 2u);
    EXPECT_EQ(creator.m_hairStyles[0].m_name, "bob");
    EXPECT_EQ(creator.m_hairStyles[0].m_label, "Bob");
    EXPECT_EQ(creator.m_hairStyles[0].m_clothing, (std::vector<std::string>{"bob02", "eyebrow001"}));
    EXPECT_TRUE(creator.m_hairStyles[1].m_clothing.empty());
    EXPECT_EQ(creator.m_hairStyles[1].m_label, "bald");
}

TEST(CharacterSpecTest, SpecWithoutCreatorHasNone) {
    const auto spec = parseCharacterSpec(R"({"formatVersion": 1, "name": "a"})");
    ASSERT_TRUE(spec);
    EXPECT_FALSE(spec.value().m_creator.has_value());
}

TEST(CharacterSpecTest, PhenotypeValuesAreReadAndSetByName) {
    Phenotype phenotype;
    phenotype.m_muscle = 0.25;
    EXPECT_DOUBLE_EQ(phenotypeValue(phenotype, "muscle"), 0.25);
    const Phenotype changed = withPhenotypeValue(phenotype, "firmness", 0.75);
    EXPECT_DOUBLE_EQ(changed.m_firmness, 0.75);
    EXPECT_DOUBLE_EQ(changed.m_muscle, 0.25);
    EXPECT_EQ(creatorShapeParameters().size(), 8u);
    for (const std::string_view name : creatorShapeParameters()) {
        EXPECT_DOUBLE_EQ(phenotypeValue(withPhenotypeValue(Phenotype{}, name, 0.125), name), 0.125) << name;
    }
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
            R"({"formatVersion": 1, "name": "a", "shading": {"skinScattering": 1.5}})",
            "shading.skinScattering"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "shading": {"hairStrands": 1}})", "shading.hairStrands"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "shading": {"clothWeave": "yes"}})", "shading.clothWeave"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "shading": {"shine": true}})", "shading.shine"},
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
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "clips": ["a.clip.json", "a.clip.json"]})", "clips[1]"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "creator": {"hats": []}})", "creator.hats"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "creator": {"shape": ["asian"]}})", "creator.shape[0]"},
        RefusedSpec{R"({"formatVersion": 1, "name": "a", "creator": {"shape": ["age", "age"]}})", "creator.shape[1]"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"shape": [{"name": "age", "range": [0.8, 0.8]}]}})",
            "creator.shape[0].range"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"shape": [{"name": "age", "range": [0.0, 1.5]}]}})",
            "creator.shape[0].range"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "body": {"phenotype": {"age": 0.4}},
                "creator": {"shape": [{"name": "age", "range": [0.5, 1.0]}]}})",
            "creator.shape[0]"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"shape": [{"range": [0, 1]}]}})",
            "creator.shape[0].name"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"shape": [{"name": "age", "step": 1}]}})",
            "creator.shape[0].step"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "body": {"phenotype": {"age": 1.5}}, "creator": {"shape": ["age"]}})",
            "creator.shape[0]"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"skinTints": [{"melanin": 0.2}]}})",
            "creator.skinTints[0].name"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"skinTints": [{"name": "x"}, {"name": "x"}]}})",
            "creator.skinTints[1].name"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"skinTints": [{"name": "x", "melanin": 2}]}})",
            "creator.skinTints[0].melanin"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"skinTints": [{"name": "x", "label": ""}]}})",
            "creator.skinTints[0].label"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"skinTints": [{"name": "a"}, {"name": "b"}, {"name": "c"},
                {"name": "d"}, {"name": "e"}, {"name": "f"}, {"name": "g"}, {"name": "h"}, {"name": "i"}]}})",
            "creator.skinTints"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"outfits": [{"name": "o", "clothing": ["hat", "hat"]}]}})",
            "creator.outfits[0].clothing[1]"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"outfits": [{"name": "o", "colours": {"hat": [1, 1, 1]}}]}})",
            "creator.outfits[0].colours.hat"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a",
                "creator": {"outfits": [{"name": "o", "clothing": ["hat"], "colours": {"hat": [1, 1]}}]}})",
            "creator.outfits[0].colours.hat"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "clothing": ["hat"], "creator": {"outfits": [{"name": "o"}]}})",
            "clothing"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"hairStyles": [{"name": "b", "clothing": ["bob"]},
                {"name": "b"}]}})",
            "creator.hairStyles[1].name"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"hairStyles": [{"name": "b", "colours": {}}]}})",
            "creator.hairStyles[0]"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"hairStyles": [{"name": "b", "clothing": [1]}]}})",
            "creator.hairStyles[0].clothing[0]"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "creator": {"hairStyles": [{"name": "a"}, {"name": "b"}, {"name": "c"},
                {"name": "d"}, {"name": "e"}, {"name": "f"}, {"name": "g"}, {"name": "h"}, {"name": "i"}]}})",
            "creator.hairStyles"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a",
                "creator": {"outfits": [{"name": "o", "clothing": ["tshirt"]}, {"name": "p", "clothing": ["bob"]}],
                            "hairStyles": [{"name": "s"}, {"name": "b", "clothing": ["brows", "bob"]}]}})",
            "creator.hairStyles[1].clothing[1]"},
        RefusedSpec{
            R"({"formatVersion": 1, "name": "a", "clothing": ["bob"],
                "creator": {"hairStyles": [{"name": "b", "clothing": ["bob"]}]}})",
            "creator.hairStyles[0].clothing[0]"}));

TEST(CharacterSpecTest, RefusesTextThatIsNotJson) {
    const auto spec = parseCharacterSpec("{not json");
    ASSERT_FALSE(spec);
    EXPECT_EQ(spec.error().m_code, ToolErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(spec.error().m_message.rfind("the spec is not valid JSON", 0), 0u) << spec.error().m_message;
}

}  // namespace
}  // namespace MakersDozen::Tools::Character
