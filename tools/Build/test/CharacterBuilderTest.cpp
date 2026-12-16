#include <cgltf.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

#include "MakersDozen/Tools/Build/CharacterBuilder.h"

namespace MakersDozen::Tools::Build {
namespace {

class CharacterBuilderTest : public ::testing::Test {
protected:
    void SetUp() override {
        auto model = Character::AnnyModel::create(MD_TEST_ANNY_MODEL);
        ASSERT_TRUE(model) << model.error().m_message;
        m_model = std::move(model).value();
        auto regions = Surface::loadImage(std::filesystem::path(MD_TEST_ANNY_MODEL).parent_path() / SKIN_REGIONS_FILE);
        ASSERT_TRUE(regions) << regions.error().m_message;
        m_regions = std::move(regions).value();
        auto wardrobe = Surface::Wardrobe::create(MD_TEST_WARDROBE);
        ASSERT_TRUE(wardrobe) << wardrobe.error().m_message;
        m_wardrobe = std::move(wardrobe).value();
    }

    static Character::CharacterSpec spec(const std::string& json) {
        auto parsed = Character::parseCharacterSpec(json);
        EXPECT_TRUE(parsed) << parsed.error().m_message;
        return parsed.value();
    }

    [[nodiscard]] BuildResources resources() const {
        return BuildResources{.m_model = m_model.get(), .m_skinRegions = &m_regions, .m_wardrobe = m_wardrobe.get()};
    }

    [[nodiscard]] static std::uint32_t baseColourSize(const BuiltCharacter& built) {
        const auto image = Surface::decodeImage(built.m_asset.m_images.at(0).m_bytes);
        EXPECT_TRUE(image);
        return image ? image.value().m_width : 0;
    }

    std::unique_ptr<Character::AnnyModel> m_model;
    Surface::RgbaImage m_regions;
    std::unique_ptr<Surface::Wardrobe> m_wardrobe;
};

TEST_F(CharacterBuilderTest, StandardRigKeepsEveryBoneAndSkinsWithTheReducedJoints) {
    const auto built = buildCharacter(spec(R"({"formatVersion": 1, "name": "probe"})"), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const BuildReport& report = built.value().m_report;
    EXPECT_EQ(report.m_bones, 104u);
    EXPECT_EQ(report.m_skinJoints, 66u);
    EXPECT_TRUE(report.m_warnings.empty());
}

TEST_F(CharacterBuilderTest, KeepsEachRoleWithinItsTriangleBudgetAndTextureSize) {
    const auto npc = buildCharacter(spec(R"({"formatVersion": 1, "name": "npc", "role": "npc"})"), resources(), ".");
    ASSERT_TRUE(npc) << npc.error().m_message;
    EXPECT_EQ(npc.value().m_report.m_triangleBudget, 4000u);
    EXPECT_LE(npc.value().m_report.m_triangles, 4000u);
    EXPECT_GT(npc.value().m_report.m_triangles, 3000u);
    EXPECT_EQ(npc.value().m_report.m_textureSize, 512u);
    EXPECT_EQ(baseColourSize(npc.value()), 512u);
    const auto hero = buildCharacter(spec(R"({"formatVersion": 1, "name": "hero", "role": "hero"})"), resources(), ".");
    ASSERT_TRUE(hero) << hero.error().m_message;
    EXPECT_LE(hero.value().m_report.m_triangles, 8000u);
    EXPECT_GT(hero.value().m_report.m_triangles, npc.value().m_report.m_triangles);
    EXPECT_EQ(hero.value().m_report.m_textureSize, 1024u);
    EXPECT_EQ(baseColourSize(hero.value()), 1024u);
}

TEST_F(CharacterBuilderTest, RecordsEachGarmentWithItsLicence) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "dressed", "clothing": ["trousers", "tshirt"]})"), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const std::vector<GarmentRecord>& garments = built.value().m_report.m_garments;
    ASSERT_EQ(garments.size(), 2u);
    EXPECT_EQ(garments[0].m_id, "trousers");
    EXPECT_EQ(garments[1].m_id, "tshirt");
    for (const GarmentRecord& garment : garments) {
        EXPECT_EQ(garment.m_licence, "MIT");
        EXPECT_EQ(garment.m_author, "MakersDozen");
    }
}

TEST_F(CharacterBuilderTest, RefusesClothingTheWardrobeLacks) {
    const auto built =
        buildCharacter(spec(R"({"formatVersion": 1, "name": "probe", "clothing": ["cape"]})"), resources(), ".");
    ASSERT_FALSE(built);
    EXPECT_EQ(built.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
    EXPECT_NE(built.error().m_message.find("cape"), std::string::npos);
}

TEST_F(CharacterBuilderTest, RefusesClothingWithoutAWardrobe) {
    BuildResources withoutWardrobe = resources();
    withoutWardrobe.m_wardrobe = nullptr;
    const auto built =
        buildCharacter(spec(R"({"formatVersion": 1, "name": "probe", "clothing": ["tshirt"]})"), withoutWardrobe, ".");
    ASSERT_FALSE(built);
    EXPECT_EQ(built.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

TEST_F(CharacterBuilderTest, RefusesMissingSkinRegions) {
    BuildResources withoutRegions = resources();
    withoutRegions.m_skinRegions = nullptr;
    const auto built = buildCharacter(spec(R"({"formatVersion": 1, "name": "probe"})"), withoutRegions, ".");
    ASSERT_FALSE(built);
    EXPECT_EQ(built.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

TEST_F(CharacterBuilderTest, WarnsAboutPhenotypesTheModelHoldsFixed) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "body": {"phenotype": {"asian": 1.0}}})"), resources(), ".");
    ASSERT_TRUE(built);
    ASSERT_EQ(built.value().m_report.m_warnings.size(), 1u);
    EXPECT_NE(built.value().m_report.m_warnings[0].find("asian"), std::string::npos);
}

TEST_F(CharacterBuilderTest, WritesTheRagdollAsComponentsOnItsAnchorBones) {
    const auto built = buildCharacter(spec(R"({"formatVersion": 1, "name": "probe"})"), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    std::size_t bodies = 0;
    for (const auto& [bone, extras] : asset.m_boneExtras) {
        if (extras.contains("junk.components") && extras["junk.components"].contains("md.RagdollBody")) {
            ++bodies;
        }
    }
    EXPECT_EQ(bodies, 16u);
    const auto knee = std::ranges::find(asset.m_skeleton.m_names, std::string("lowerleg01.L"));
    const auto kneeBone = static_cast<std::uint32_t>(knee - asset.m_skeleton.m_names.begin());
    ASSERT_TRUE(asset.m_boneExtras.contains(kneeBone));
    const nlohmann::json& components = asset.m_boneExtras.at(kneeBone).at("junk.components");
    EXPECT_EQ(components.at("md.RagdollBody").at("name"), "shin.L");
    EXPECT_EQ(components.at("md.RagdollBody").at("parent"), "thigh.L");
    EXPECT_EQ(components.at("md.RagdollJoint").at("kind"), "hinge");
    EXPECT_EQ(built.value().m_report.m_ragdollBodies, 16u);
    EXPECT_GT(built.value().m_report.m_mass, 45.0);
    EXPECT_EQ(asset.m_assetExtras.at("makersDozen").at("ragdoll"), "full");
    EXPECT_EQ(asset.m_assetExtras.at("makersDozen").at("jointLimits"), "default");
    EXPECT_EQ(reportJson(built.value().m_report).at("ragdollBodies"), 16);
}

TEST_F(CharacterBuilderTest, AnOldReducedCharacterGetsTwelveBodiesWithElderlyLimits) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "elder", "body": {"phenotype": {"age": 0.95}},
                 "ragdoll": {"profile": "reduced", "limits": "auto"}})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    EXPECT_EQ(built.value().m_report.m_ragdollBodies, 12u);
    EXPECT_EQ(built.value().m_asset.m_assetExtras.at("makersDozen").at("ragdoll"), "reduced");
    EXPECT_EQ(built.value().m_asset.m_assetExtras.at("makersDozen").at("jointLimits"), "elderly");
}

TEST_F(CharacterBuilderTest, WritesAGlbWithOneTexturedMaterialAStandardReaderLoads) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "rig": "light", "clothing": ["tshirt"]})"), resources(), ".");
    ASSERT_TRUE(built);
    const std::filesystem::path output = std::filesystem::temp_directory_path() / "md-build-test";
    std::filesystem::remove_all(output);
    ASSERT_TRUE(writeCharacter(built.value(), output));
    const std::string path = (output / "probe.glb").string();
    cgltf_options options{};
    cgltf_data* data = nullptr;
    ASSERT_EQ(cgltf_parse_file(&options, path.c_str(), &data), cgltf_result_success);
    EXPECT_EQ(cgltf_load_buffers(&options, data, path.c_str()), cgltf_result_success);
    EXPECT_EQ(cgltf_validate(data), cgltf_result_success);
    ASSERT_EQ(data->skins_count, 1u);
    EXPECT_EQ(data->skins[0].joints_count, 25u);
    ASSERT_EQ(data->materials_count, 1u);
    EXPECT_NE(data->materials[0].pbr_metallic_roughness.base_color_texture.texture, nullptr);
    EXPECT_NE(data->materials[0].normal_texture.texture, nullptr);
    ASSERT_EQ(data->meshes_count, 1u);
    EXPECT_EQ(data->meshes[0].primitives_count, 1u);
    std::size_t nodesWithBodies = 0;
    for (std::size_t node = 0; node < data->nodes_count; ++node) {
        cgltf_size size = 0;
        cgltf_copy_extras_json(data, &data->nodes[node].extras, nullptr, &size);
        std::string extras(size, '\0');
        cgltf_copy_extras_json(data, &data->nodes[node].extras, extras.data(), &size);
        if (extras.find("md.RagdollBody") != std::string::npos) {
            ++nodesWithBodies;
        }
    }
    EXPECT_EQ(nodesWithBodies, 16u);
    cgltf_free(data);
    EXPECT_TRUE(std::filesystem::is_regular_file(output / "probe.report.json"));
    std::filesystem::remove_all(output);
}

}  // namespace
}  // namespace MakersDozen::Tools::Build
