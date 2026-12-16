#include <cgltf.h>
#include <gtest/gtest.h>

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
    }

    static Character::CharacterSpec spec(const std::string& json) {
        auto parsed = Character::parseCharacterSpec(json);
        EXPECT_TRUE(parsed) << parsed.error().m_message;
        return parsed.value();
    }

    std::unique_ptr<Character::AnnyModel> m_model;
};

TEST_F(CharacterBuilderTest, StandardRigKeepsEveryBoneAndSkinsWithTheReducedJoints) {
    const auto built = buildCharacter(spec(R"({"formatVersion": 1, "name": "probe"})"), *m_model, ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const BuildReport& report = built.value().m_report;
    EXPECT_EQ(report.m_bones, 104u);
    EXPECT_EQ(report.m_skinJoints, 66u);
    EXPECT_EQ(report.m_triangles, m_model->triangleCount());
    EXPECT_TRUE(report.m_warnings.empty());
}

TEST_F(CharacterBuilderTest, WarnsAboutPhenotypesTheModelHoldsFixed) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "body": {"phenotype": {"asian": 1.0}}})"), *m_model, ".");
    ASSERT_TRUE(built);
    ASSERT_EQ(built.value().m_report.m_warnings.size(), 1u);
    EXPECT_NE(built.value().m_report.m_warnings[0].find("asian"), std::string::npos);
}

TEST_F(CharacterBuilderTest, WritesAGlbAStandardReaderLoads) {
    const auto built = buildCharacter(spec(R"({"formatVersion": 1, "name": "probe", "rig": "light"})"), *m_model, ".");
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
    cgltf_free(data);
    EXPECT_TRUE(std::filesystem::is_regular_file(output / "probe.report.json"));
    std::filesystem::remove_all(output);
}

}  // namespace
}  // namespace MakersDozen::Tools::Build
