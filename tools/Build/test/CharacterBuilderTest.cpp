#include <cgltf.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include "MakersDozen/Tools/Build/CharacterBuilder.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Motion/ClipExport.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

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

TEST_F(CharacterBuilderTest, TheMeshCarriesTheSpecsLevelOfDetailSettings) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "lod": {"levels": 3, "ratio": 0.5}})"), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const nlohmann::json& extras = built.value().m_asset.m_meshExtras;
    EXPECT_EQ(extras.at("junk.lod.levels"), 3);
    EXPECT_DOUBLE_EQ(extras.at("junk.lod.ratio").get<double>(), 0.5);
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
    ASSERT_NE(data->materials[0].pbr_metallic_roughness.metallic_roughness_texture.texture, nullptr);
    EXPECT_EQ(
        data->materials[0].occlusion_texture.texture,
        data->materials[0].pbr_metallic_roughness.metallic_roughness_texture.texture);
    EXPECT_FLOAT_EQ(data->materials[0].pbr_metallic_roughness.roughness_factor, 1.0f);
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

constexpr double PACKING_SLACK = 0.9;

struct RegionDensity {
    double m_atlasArea = 0.0;
    double m_worldArea = 0.0;

    [[nodiscard]] double texelsPerMetre() const {
        return std::sqrt(m_atlasArea / m_worldArea);
    }
};

bool descendsFrom(const Character::Skeleton& skeleton, std::uint32_t bone, const std::string& ancestor) {
    for (auto current = static_cast<std::int32_t>(bone); current >= 0;
         current = skeleton.m_parents[static_cast<std::size_t>(current)]) {
        if (skeleton.m_names[static_cast<std::size_t>(current)] == ancestor) {
            return true;
        }
    }
    return false;
}

RegionDensity atlasDensityUnder(const Gltf::CharacterAsset& asset, const std::string& ancestor) {
    RegionDensity density;
    const Character::CharacterMesh& mesh = asset.m_mesh;
    for (std::size_t corner = 0; corner + 2 < mesh.m_indices.size(); corner += 3) {
        const Character::MeshVertex& a = mesh.m_vertices[mesh.m_indices[corner]];
        const Character::MeshVertex& b = mesh.m_vertices[mesh.m_indices[corner + 1]];
        const Character::MeshVertex& c = mesh.m_vertices[mesh.m_indices[corner + 2]];
        bool inside = true;
        for (const Character::MeshVertex* vertex : {&a, &b, &c}) {
            inside = inside && descendsFrom(asset.m_skeleton, asset.m_skeleton.m_joints[vertex->m_joints[0]], ancestor);
        }
        if (!inside) {
            continue;
        }
        const Common::Vec3d ab{
            b.m_position[0] - a.m_position[0], b.m_position[1] - a.m_position[1], b.m_position[2] - a.m_position[2]};
        const Common::Vec3d ac{
            c.m_position[0] - a.m_position[0], c.m_position[1] - a.m_position[1], c.m_position[2] - a.m_position[2]};
        density.m_worldArea += 0.5 * Common::length(Common::cross(ab, ac));
        density.m_atlasArea += 0.5 * std::abs(
                                         (b.m_uv[0] - a.m_uv[0]) * (c.m_uv[1] - a.m_uv[1]) -
                                         (b.m_uv[1] - a.m_uv[1]) * (c.m_uv[0] - a.m_uv[0]));
    }
    return density;
}

TEST_F(CharacterBuilderTest, GivesTheFaceAndHandsMoreAtlasTexelsPerMetreThanTheBodyOnEitherRig) {
    for (const std::string rig : {"light", "standard"}) {
        const auto built = buildCharacter(
            spec(R"({"formatVersion": 1, "name": "probe", "rig": ")" + rig + R"(", "clothing": ["tshirt"]})"),
            resources(),
            ".");
        ASSERT_TRUE(built) << built.error().m_message;
        const Gltf::CharacterAsset& asset = built.value().m_asset;
        const double face = atlasDensityUnder(asset, "head").texelsPerMetre();
        const double hand = atlasDensityUnder(asset, "wrist.L").texelsPerMetre();
        const double shin = atlasDensityUnder(asset, "lowerleg01.L").texelsPerMetre();
        EXPECT_NEAR(face / shin, 2.5, 0.25) << rig;
        EXPECT_NEAR(hand / shin, 1.5, 0.15) << rig;
    }
}

TEST_F(CharacterBuilderTest, GivesAnUntexturedGarmentSoLittleAtlasThatTheFaceKeepsItsTexels) {
    const auto bare =
        buildCharacter(spec(R"({"formatVersion": 1, "name": "probe", "rig": "light"})"), resources(), ".");
    const auto dressed = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "rig": "light", "clothing": ["tshirt"]})"), resources(), ".");
    ASSERT_TRUE(bare) << bare.error().m_message;
    ASSERT_TRUE(dressed) << dressed.error().m_message;
    EXPECT_GT(
        atlasDensityUnder(dressed.value().m_asset, "head").texelsPerMetre(),
        PACKING_SLACK * atlasDensityUnder(bare.value().m_asset, "head").texelsPerMetre());
}

TEST_F(CharacterBuilderTest, HidesTheSkinThatClothingCoversWithoutAListOfHiddenVertices) {
    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "md_unlisted_wardrobe";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const std::filesystem::path source = MD_TEST_WARDROBE;
    for (const char* file : {"tshirt.obj", "tshirt.mhmat"}) {
        std::filesystem::copy_file(source / file, directory / file);
    }
    const auto proxy = Common::readFileText(source / "tshirt.mhclo");
    ASSERT_TRUE(proxy);
    const std::string unlisted = proxy.value().substr(0, proxy.value().find("delete_verts"));
    ASSERT_TRUE(Common::writeFileText(directory / "tshirt.mhclo", unlisted));
    auto wardrobe = Surface::Wardrobe::create(directory);
    ASSERT_TRUE(wardrobe) << wardrobe.error().m_message;
    BuildResources unlistedResources = resources();
    unlistedResources.m_wardrobe = wardrobe.value().get();
    const std::string shading = R"(, "shading": {"skinScattering": 0.5})";
    const auto bare = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "rig": "light")" + shading + "}"), unlistedResources, ".");
    const auto dressed = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "rig": "light", "clothing": ["tshirt"])" + shading + "}"),
        unlistedResources,
        ".");
    std::filesystem::remove_all(directory);
    ASSERT_TRUE(bare && dressed);
    const auto torsoSkin = [](const Gltf::CharacterAsset& asset) {
        std::size_t triangles = 0;
        const Character::CharacterMesh& mesh = asset.m_mesh;
        for (std::size_t corner = 0; corner + 2 < mesh.m_indices.size(); corner += 3) {
            const Character::MeshVertex& vertex = mesh.m_vertices[mesh.m_indices[corner]];
            triangles +=
                vertex.m_position[1] > 1.1f && vertex.m_position[1] < 1.35f && std::abs(vertex.m_position[0]) < 0.12f
                    ? 1U
                    : 0U;
        }
        return triangles;
    };
    EXPECT_GT(torsoSkin(bare.value().m_asset), 100u);
    EXPECT_LT(torsoSkin(dressed.value().m_asset), torsoSkin(bare.value().m_asset) / 10);
}

TEST_F(CharacterBuilderTest, KeepsTheSkinUnderHairAndOtherCutouts) {
    const std::string shading = R"(, "lod": {"lod0Triangles": 60000}, "shading": {"skinScattering": 0.5})";
    const auto bare = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "rig": "light")" + shading + "}"), resources(), ".");
    const auto haired = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "rig": "light", "clothing": ["bob02"])" + shading + "}"),
        resources(),
        ".");
    ASSERT_TRUE(bare && haired);
    const auto scalp = [](const Gltf::CharacterAsset& asset) {
        std::size_t triangles = 0;
        for (std::size_t corner = 0; corner + 2 < asset.m_mesh.m_indices.size(); corner += 3) {
            triangles += asset.m_mesh.m_vertices[asset.m_mesh.m_indices[corner]].m_position[1] > 1.6f ? 1U : 0U;
        }
        return triangles;
    };
    EXPECT_GT(scalp(bare.value().m_asset), 50u);
    EXPECT_EQ(scalp(haired.value().m_asset), scalp(bare.value().m_asset));
}

TEST_F(CharacterBuilderTest, DrawsACutoutGarmentAsAPartWithItsOwnTextureAfterTheAtlasedVertices) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "rig": "light", "textureSize": 256,
                 "clothing": ["tshirt", "eyebrow001"]})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    ASSERT_EQ(asset.m_parts.size(), 1u);
    const Gltf::CharacterPart& brows = asset.m_parts[0];
    EXPECT_TRUE(brows.m_material.m_cutout);
    EXPECT_FALSE(asset.m_material.m_cutout);
    EXPECT_EQ(brows.m_material.m_name, "probe_eyebrow001_material");
    ASSERT_EQ(asset.m_images.size(), 4u);
    ASSERT_EQ(brows.m_material.m_baseColorImage, std::optional<std::uint32_t>(3u));
    EXPECT_EQ(asset.m_images[3].m_name, "probe_eyebrow001_baseColor");
    EXPECT_FLOAT_EQ(brows.m_material.m_roughnessFactor, m_wardrobe->find("eyebrow001")->m_roughness);
    const std::uint32_t atlased = *std::ranges::max_element(asset.m_mesh.m_indices) + 1;
    EXPECT_GE(*std::ranges::min_element(brows.m_indices), atlased);
    EXPECT_EQ(*std::ranges::max_element(brows.m_indices) + 1, asset.m_mesh.m_vertices.size());
    const Surface::Garment& garment = *m_wardrobe->find("eyebrow001");
    EXPECT_FALSE(brows.m_indices.empty());
    EXPECT_LE(brows.m_indices.size(), garment.m_triangles.size());
    EXPECT_EQ(built.value().m_report.m_triangles, (asset.m_mesh.m_indices.size() + brows.m_indices.size()) / 3);
    const std::array<float, 2>& uv = asset.m_mesh.m_vertices[brows.m_indices[0]].m_uv;
    EXPECT_TRUE(std::ranges::find(garment.m_uvs, uv) != garment.m_uvs.end());
    for (std::uint32_t browVertex = atlased; browVertex < asset.m_mesh.m_vertices.size(); ++browVertex) {
        const std::array<float, 3>& position = asset.m_mesh.m_vertices[browVertex].m_position;
        EXPECT_TRUE(std::ranges::none_of(
            asset.m_mesh.m_indices,
            [&](std::uint32_t corner) { return asset.m_mesh.m_vertices[corner].m_position == position; }))
            << "brow vertex " << browVertex << " is also in the atlased mesh";
    }
}

TEST_F(CharacterBuilderTest, ACutoutGarmentWithoutATextureIsTintedByItsColour) {
    Surface::Garment brows = *m_wardrobe->find("eyebrow001");
    brows.m_texture.reset();
    brows.m_colour = {1.0f, 0.5f, 0.0f, 1.0f};
    auto wardrobe = Surface::Wardrobe::fromGarments({*m_wardrobe->find("tshirt"), brows});
    ASSERT_TRUE(wardrobe);
    BuildResources untextured = resources();
    untextured.m_wardrobe = wardrobe.value().get();
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "rig": "light", "textureSize": 256,
                 "clothing": ["tshirt", "eyebrow001"]})"),
        untextured,
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    ASSERT_EQ(built.value().m_asset.m_parts.size(), 1u);
    const Gltf::CharacterMaterial& material = built.value().m_asset.m_parts[0].m_material;
    EXPECT_FALSE(material.m_baseColorImage.has_value());
    EXPECT_EQ(built.value().m_asset.m_images.size(), 3u);
    EXPECT_FLOAT_EQ(material.m_baseColorFactor[0], 1.0f);
    EXPECT_NEAR(material.m_baseColorFactor[1], 0.214f, 0.001f);
    EXPECT_FLOAT_EQ(material.m_baseColorFactor[2], 0.0f);
}

constexpr const char* SHADED_SPEC = R"({"formatVersion": 1, "name": "probe", "rig": "light", "textureSize": 256,
    "clothing": ["trousers", "tshirt", "eyebrow001", "bob02"],
    "shading": {"skinScattering": 0.8, "hairStrands": true, "clothWeave": true}})";

std::vector<std::uint32_t> verticesOf(std::span<const std::uint32_t> indices) {
    std::vector<std::uint32_t> vertices(indices.begin(), indices.end());
    std::ranges::sort(vertices);
    vertices.erase(std::ranges::unique(vertices).begin(), vertices.end());
    return vertices;
}

TEST_F(CharacterBuilderTest, ScatteringSkinIsDrawnAloneWithItsCurvatureAndThicknessAndClothingAsTheLastPart) {
    const auto built = buildCharacter(spec(SHADED_SPEC), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    ASSERT_EQ(asset.m_parts.size(), 5u);
    const Gltf::CharacterPart& clothing = asset.m_parts.back();
    EXPECT_EQ(clothing.m_material.m_name, "probe_clothing_material");
    EXPECT_FALSE(clothing.m_material.m_skin.has_value());
    EXPECT_EQ(clothing.m_material.m_baseColorImage, asset.m_material.m_baseColorImage);
    EXPECT_EQ(clothing.m_material.m_normalImage, asset.m_material.m_normalImage);
    for (const std::uint32_t vertex : verticesOf(asset.m_mesh.m_indices)) {
        ASSERT_NE(asset.m_mesh.m_vertices[vertex].m_sourceVertex, Character::NO_SOURCE_VERTEX) << vertex;
    }
    for (const std::uint32_t vertex : verticesOf(clothing.m_indices)) {
        ASSERT_EQ(asset.m_mesh.m_vertices[vertex].m_sourceVertex, Character::NO_SOURCE_VERTEX) << vertex;
    }
    std::size_t corners = asset.m_mesh.m_indices.size();
    for (const Gltf::CharacterPart& part : asset.m_parts) {
        corners += part.m_indices.size();
    }
    EXPECT_EQ(built.value().m_report.m_triangles, corners / 3);
    ASSERT_TRUE(asset.m_material.m_skin.has_value());
    const Gltf::SkinShading& skin = *asset.m_material.m_skin;
    EXPECT_FLOAT_EQ(skin.m_scattering, 0.8f);
    ASSERT_TRUE(skin.m_image.has_value());
    EXPECT_EQ(asset.m_images.at(*skin.m_image).m_name, "probe_skin");
    const auto map = Surface::decodeImage(asset.m_images.at(*skin.m_image).m_bytes);
    ASSERT_TRUE(map);
    EXPECT_EQ(map.value().m_width, 128u);
    std::size_t thin = 0;
    std::size_t thick = 0;
    std::size_t curved = 0;
    for (std::uint32_t y = 0; y < map.value().m_height; ++y) {
        for (std::uint32_t x = 0; x < map.value().m_width; ++x) {
            const Surface::Colour texel = Surface::pixel(map.value(), x, y);
            thin += texel[1] < 0.5f ? 1U : 0U;
            thick += texel[1] > 0.99f ? 1U : 0U;
            curved += texel[0] > 0.1f ? 1U : 0U;
        }
    }
    EXPECT_GT(thin, 0u);
    EXPECT_GT(thick, thin);
    EXPECT_GT(curved, 0u);
    std::size_t plain = 0;
    const std::size_t triangles = clothing.m_indices.size() / 3;
    for (std::size_t corner = 0; corner + 2 < clothing.m_indices.size(); corner += 3) {
        std::array<float, 2> centre{};
        for (std::size_t i = 0; i < 3; ++i) {
            centre[0] += asset.m_mesh.m_vertices[clothing.m_indices[corner + i]].m_uv[0] / 3.0f;
            centre[1] += asset.m_mesh.m_vertices[clothing.m_indices[corner + i]].m_uv[1] / 3.0f;
        }
        const Surface::Colour texel = Surface::pixel(
            map.value(),
            std::min(static_cast<std::uint32_t>(centre[0] * 128.0f), 127u),
            std::min(static_cast<std::uint32_t>(centre[1] * 128.0f), 127u));
        plain += texel[0] < 0.01f && texel[1] > 0.99f ? 1U : 0U;
    }
    EXPECT_GT(plain, triangles * 9 / 10);
}

std::array<double, 3> meanOpaqueColour(const Surface::RgbaImage& texture) {
    std::array<double, 3> sum{};
    double opaque = 0.0;
    for (std::uint32_t y = 0; y < texture.m_height; ++y) {
        for (std::uint32_t x = 0; x < texture.m_width; ++x) {
            const Surface::Colour texel = Surface::pixel(texture, x, y);
            if (texel[3] >= 0.5f) {
                for (std::size_t channel = 0; channel < 3; ++channel) {
                    sum[channel] += Surface::srgbToLinear(texel[channel]);
                }
                opaque += 1.0;
            }
        }
    }
    return {sum[0] / opaque, sum[1] / opaque, sum[2] / opaque};
}

TEST_F(CharacterBuilderTest, HairWithStrandsGrowsTwoLayersOfCardsDrawnWithStrandShadingOverADarkUndercoat) {
    const auto built = buildCharacter(spec(SHADED_SPEC), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    ASSERT_EQ(asset.m_parts.size(), 5u);
    const Gltf::CharacterMaterial& brows = asset.m_parts[0].m_material;
    EXPECT_FALSE(brows.m_strand.has_value());
    EXPECT_FLOAT_EQ(brows.m_baseColorFactor[0], 1.0f);
    const Gltf::CharacterMaterial& undercoat = asset.m_parts[1].m_material;
    EXPECT_EQ(undercoat.m_name, "probe_bob02_material");
    EXPECT_FALSE(undercoat.m_strand.has_value());
    EXPECT_FLOAT_EQ(undercoat.m_baseColorFactor[0], 0.6f);
    EXPECT_FLOAT_EQ(undercoat.m_roughnessFactor, 0.8f);
    const std::array<double, 3> hairColour = meanOpaqueColour(*m_wardrobe->find("bob02")->m_texture);
    const Gltf::CharacterPart& under = asset.m_parts[2];
    const Gltf::CharacterPart& outer = asset.m_parts[3];
    EXPECT_EQ(under.m_material.m_name, "probe_bob02_underStrands_material");
    EXPECT_EQ(outer.m_material.m_name, "probe_bob02_strands_material");
    for (const auto& [part, share, specular] : {std::tuple{&under, 0.85, 0.2f}, std::tuple{&outer, 1.0, 0.35f}}) {
        const Gltf::CharacterMaterial& material = part->m_material;
        EXPECT_TRUE(material.m_cutout);
        ASSERT_TRUE(material.m_strand.has_value());
        EXPECT_FALSE(material.m_strand->m_flowImage.has_value());
        EXPECT_FLOAT_EQ(material.m_strand->m_primaryColour[0], 0.6f);
        EXPECT_FLOAT_EQ(material.m_strand->m_specular, specular);
        EXPECT_FLOAT_EQ(material.m_strand->m_shiftScale, 0.3f);
        ASSERT_TRUE(material.m_strand->m_shiftImage.has_value());
        EXPECT_EQ(asset.m_images.at(*material.m_strand->m_shiftImage).m_name, "probe_strandShift");
        for (std::size_t channel = 0; channel < 3; ++channel) {
            EXPECT_NEAR(material.m_baseColorFactor[channel], share * hairColour[channel], 1.0e-4);
            EXPECT_NEAR(material.m_strand->m_secondaryColour[channel], share * hairColour[channel], 1.0e-4);
        }
        ASSERT_TRUE(material.m_baseColorImage.has_value());
        EXPECT_EQ(asset.m_images.at(*material.m_baseColorImage).m_name, "probe_strands");
        ASSERT_GT(part->m_indices.size(), 300u);
    }
    const auto tile = Surface::decodeImage(asset.m_images.at(*outer.m_material.m_baseColorImage).m_bytes);
    ASSERT_TRUE(tile);
    EXPECT_EQ(tile.value().m_width, 512u);
    EXPECT_EQ(tile.value().m_height, 256u);
    EXPECT_GT(*std::ranges::min_element(under.m_indices), *std::ranges::max_element(asset.m_parts[1].m_indices));
    EXPECT_GT(*std::ranges::min_element(outer.m_indices), *std::ranges::max_element(under.m_indices));
    EXPECT_EQ(*std::ranges::max_element(outer.m_indices) + 1, asset.m_mesh.m_vertices.size());
    for (const Gltf::CharacterPart* part : {&under, &outer}) {
        const bool swaying = std::ranges::any_of(part->m_indices, [&](std::uint32_t vertex) {
            const Character::MeshVertex& card = asset.m_mesh.m_vertices[vertex];
            return std::ranges::any_of(
                std::views::iota(std::size_t{0}, card.m_joints.size()), [&](std::size_t influence) {
                    return card.m_weights[influence] > 0.0f &&
                           asset.m_skeleton.m_names[asset.m_skeleton.m_joints[card.m_joints[influence]]].find(
                               "_guide") != std::string::npos;
                });
        });
        EXPECT_TRUE(swaying);
    }
    EXPECT_FALSE(asset.m_material.m_strand.has_value());
    EXPECT_FALSE(asset.m_parts.back().m_material.m_strand.has_value());
}

/// The brightness, in linear light, of the skin texel under the top of the head or, otherwise, the tip of a hand.
double skinLuminanceAt(const Gltf::CharacterAsset& asset, const Surface::RgbaImage& baseColour, bool top) {
    std::optional<std::uint32_t> chosen;
    for (const std::uint32_t vertex : verticesOf(asset.m_mesh.m_indices)) {
        const std::array<float, 3>& position = asset.m_mesh.m_vertices[vertex].m_position;
        const float score = top ? position[1] : std::abs(position[0]);
        if (!chosen || score > (top ? asset.m_mesh.m_vertices[*chosen].m_position[1]
                                    : std::abs(asset.m_mesh.m_vertices[*chosen].m_position[0]))) {
            chosen = vertex;
        }
    }
    if (!chosen) {
        ADD_FAILURE() << "no drawn skin";
        return 0.0;
    }
    const std::array<float, 2>& uv = asset.m_mesh.m_vertices[*chosen].m_uv;
    const Surface::Colour texel = Surface::pixel(
        baseColour,
        std::min(static_cast<std::uint32_t>(uv[0] * static_cast<float>(baseColour.m_width)), baseColour.m_width - 1),
        std::min(static_cast<std::uint32_t>(uv[1] * static_cast<float>(baseColour.m_height)), baseColour.m_height - 1));
    return Surface::srgbToLinear(texel[0]) + Surface::srgbToLinear(texel[1]) + Surface::srgbToLinear(texel[2]);
}

TEST_F(CharacterBuilderTest, TintsTheScalpUnderStrandHairTowardTheHairsColour) {
    const auto built = buildCharacter(spec(SHADED_SPEC), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    const auto baseColour = Surface::decodeImage(asset.m_images.at(*asset.m_material.m_baseColorImage).m_bytes);
    ASSERT_TRUE(baseColour);
    EXPECT_LT(
        skinLuminanceAt(asset, baseColour.value(), true), 0.6 * skinLuminanceAt(asset, baseColour.value(), false));
    std::string plain = SHADED_SPEC;
    plain.replace(
        plain.find("\"hairStrands\": true"), std::string("\"hairStrands\": true").size(), "\"hairStrands\": false");
    const auto bare = buildCharacter(spec(plain), resources(), ".");
    ASSERT_TRUE(bare) << bare.error().m_message;
    const auto bareColour = Surface::decodeImage(
        bare.value().m_asset.m_images.at(*bare.value().m_asset.m_material.m_baseColorImage).m_bytes);
    ASSERT_TRUE(bareColour);
    EXPECT_GT(
        skinLuminanceAt(bare.value().m_asset, bareColour.value(), true),
        0.6 * skinLuminanceAt(bare.value().m_asset, bareColour.value(), false));
}

/// How many vertices of the body's skin have a texel darker by more than a third in `tinted` than in `plain`, two
/// builds of one character with and without strand cards.
std::size_t darkenedSkin(const Gltf::CharacterAsset& tinted, const Gltf::CharacterAsset& plain) {
    const auto image = [](const Gltf::CharacterAsset& asset) {
        auto decoded = Surface::decodeImage(asset.m_images.at(*asset.m_material.m_baseColorImage).m_bytes);
        EXPECT_TRUE(decoded);
        return std::move(decoded).value();
    };
    const Surface::RgbaImage tintedColour = image(tinted);
    const Surface::RgbaImage plainColour = image(plain);
    const auto brightness = [](const Surface::RgbaImage& colour, const std::array<float, 2>& uv) {
        const Surface::Colour texel = Surface::pixel(
            colour,
            std::min(static_cast<std::uint32_t>(uv[0] * static_cast<float>(colour.m_width)), colour.m_width - 1),
            std::min(static_cast<std::uint32_t>(uv[1] * static_cast<float>(colour.m_height)), colour.m_height - 1));
        return Surface::srgbToLinear(texel[0]) + Surface::srgbToLinear(texel[1]) + Surface::srgbToLinear(texel[2]);
    };
    std::size_t darkened = 0;
    for (const std::uint32_t vertex : verticesOf(tinted.m_mesh.m_indices)) {
        const Character::MeshVertex& meshVertex = tinted.m_mesh.m_vertices[vertex];
        if (meshVertex.m_sourceVertex == Character::NO_SOURCE_VERTEX) {
            continue;
        }
        const float before = brightness(plainColour, plain.m_mesh.m_vertices[vertex].m_uv);
        darkened += brightness(tintedColour, meshVertex.m_uv) < 0.66f * before ? 1U : 0U;
    }
    return darkened;
}

TEST_F(CharacterBuilderTest, TintsOnlyTheSkinThatEveryHairStyleCovers) {
    const auto kit = [](const char* hairStyles, bool strands) {
        return CharacterBuilderTest::spec(
            std::string(R"({"formatVersion": 1, "name": "kit", "textureSize": 256, "lod": {"lod0Triangles": 60000},
                "shading": {"hairStrands": )") +
            (strands ? "true" : "false") +
            R"(}, "creator": {"outfits": [{"name": "tee", "clothing": ["tshirt"]}], "hairStyles": [)" + hairStyles +
            "]}}");
    };
    const auto darkened = [&](const char* hairStyles) {
        const auto tinted = buildCharacter(kit(hairStyles, true), resources(), ".");
        const auto plain = buildCharacter(kit(hairStyles, false), resources(), ".");
        EXPECT_TRUE(tinted) << tinted.error().m_message;
        EXPECT_TRUE(plain) << plain.error().m_message;
        return darkenedSkin(tinted.value().m_asset, plain.value().m_asset);
    };
    const char* bob = R"({"name": "bob", "clothing": ["bob02"]})";
    const char* both = R"({"name": "bob", "clothing": ["bob02"]}, {"name": "short", "clothing": ["short02"]})";
    const std::size_t underBob = darkened(bob);
    const std::size_t underBoth = darkened(both);
    EXPECT_GT(underBoth, 0u);
    EXPECT_LT(underBoth, underBob);
}

TEST_F(CharacterBuilderTest, WovenClothingTilesAThreadEveryMillimetreAndTakesASheenOfItsOwnColour) {
    const auto built = buildCharacter(spec(SHADED_SPEC), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    const Gltf::CharacterPart& clothing = asset.m_parts.back();
    ASSERT_TRUE(clothing.m_material.m_detailNormal.has_value());
    const Gltf::DetailNormal& weave = *clothing.m_material.m_detailNormal;
    EXPECT_EQ(asset.m_images.at(weave.m_image).m_name, "probe_weave");
    double worldArea = 0.0;
    double textureArea = 0.0;
    for (std::size_t corner = 0; corner + 2 < clothing.m_indices.size(); corner += 3) {
        const auto& a = asset.m_mesh.m_vertices[clothing.m_indices[corner]];
        const auto& b = asset.m_mesh.m_vertices[clothing.m_indices[corner + 1]];
        const auto& c = asset.m_mesh.m_vertices[clothing.m_indices[corner + 2]];
        const Common::Vec3d ab{
            b.m_position[0] - a.m_position[0], b.m_position[1] - a.m_position[1], b.m_position[2] - a.m_position[2]};
        const Common::Vec3d ac{
            c.m_position[0] - a.m_position[0], c.m_position[1] - a.m_position[1], c.m_position[2] - a.m_position[2]};
        worldArea += 0.5 * Common::length(Common::cross(ab, ac));
        textureArea += 0.5 * std::abs(
                                 (b.m_uv[0] - a.m_uv[0]) * (c.m_uv[1] - a.m_uv[1]) -
                                 (c.m_uv[0] - a.m_uv[0]) * (b.m_uv[1] - a.m_uv[1]));
    }
    EXPECT_NEAR(weave.m_tiling, std::sqrt(worldArea / textureArea) / 0.016, 0.01);
    EXPECT_LT(weave.m_fadeStart, weave.m_fadeEnd);
    ASSERT_TRUE(clothing.m_material.m_sheen.has_value());
    EXPECT_EQ(clothing.m_material.m_sheen->m_colourImage, clothing.m_material.m_baseColorImage);
    EXPECT_FALSE(asset.m_material.m_detailNormal.has_value());
    EXPECT_FALSE(asset.m_material.m_sheen.has_value());
}

TEST_F(CharacterBuilderTest, PlainShadingKeepsSkinAndClothingTogetherWithoutExtraMaps) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "rig": "light", "textureSize": 256,
                 "clothing": ["tshirt", "eyebrow001"]})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    ASSERT_EQ(asset.m_parts.size(), 1u);
    EXPECT_FALSE(asset.m_material.m_skin.has_value());
    EXPECT_FALSE(asset.m_parts[0].m_material.m_strand.has_value());
    EXPECT_EQ(asset.m_images.size(), 4u);
}

TEST_F(CharacterBuilderTest, WovenClothingAloneStillDrawsClothingApartFromThePlainSkin) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "rig": "light", "textureSize": 256,
                 "clothing": ["tshirt"], "shading": {"clothWeave": true}})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    ASSERT_EQ(asset.m_parts.size(), 1u);
    EXPECT_TRUE(asset.m_parts[0].m_material.m_detailNormal.has_value());
    EXPECT_FALSE(asset.m_material.m_skin.has_value());
    EXPECT_FALSE(asset.m_material.m_detailNormal.has_value());
}

TEST_F(CharacterBuilderTest, ScatteringSkinAloneDrawsClothingApartButNotWoven) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "rig": "light", "textureSize": 256,
                 "clothing": ["tshirt"], "shading": {"skinScattering": 0.5}})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    ASSERT_EQ(asset.m_parts.size(), 1u);
    EXPECT_FALSE(asset.m_parts[0].m_material.m_detailNormal.has_value());
    EXPECT_FALSE(asset.m_parts[0].m_material.m_sheen.has_value());
    EXPECT_TRUE(asset.m_material.m_skin.has_value());
}

TEST_F(CharacterBuilderTest, ScatteringSkinOnAnUndressedCharacterHasNoClothingPart) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "rig": "light", "textureSize": 256,
                 "shading": {"skinScattering": 1.0}})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    EXPECT_TRUE(built.value().m_asset.m_parts.empty());
    EXPECT_TRUE(built.value().m_asset.m_material.m_skin.has_value());
}

constexpr const char* KIT_SPEC = R"({
    "formatVersion": 1,
    "name": "kit",
    "textureSize": 128,
    "lod": {"lod0Triangles": 2000},
    "creator": {
        "skinTints": [{"name": "light", "melanin": 0.1}, {"name": "deep", "label": "Deep", "melanin": 0.9}],
        "outfits": [{"name": "red", "clothing": ["tshirt"], "colours": {"tshirt": [1, 0, 0]}},
                    {"name": "blue", "clothing": ["tshirt"], "colours": {"tshirt": [0, 0, 1]}}]
    }
})";

const nlohmann::json& componentOf(const nlohmann::json& extras, const char* type) {
    return extras.at("junk.components").at(type);
}

std::vector<std::string> stringValues(const nlohmann::json& property) {
    EXPECT_EQ(property.at("arrayOf"), "string");
    return property.at("values").get<std::vector<std::string>>();
}

TEST_F(CharacterBuilderTest, BuildsOneCharacterPerOutfitThatSwitchesBetweenEverySkinTint) {
    const auto built = buildCharacters(spec(KIT_SPEC), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const std::vector<BuiltCharacter>& characters = built.value();
    ASSERT_EQ(characters.size(), 2u);
    const std::vector<std::string> names{"kit-red", "kit-blue"};
    for (std::size_t i = 0; i < names.size(); ++i) {
        EXPECT_EQ(characters[i].m_report.m_name, names[i]);
        EXPECT_EQ(characters[i].m_asset.m_name, names[i]);
        ASSERT_EQ(characters[i].m_report.m_garments.size(), 1u);
        EXPECT_EQ(characters[i].m_report.m_garments[0].m_id, "tshirt");
        EXPECT_EQ(characters[i].m_report.m_morphTargets, 0u);
        const std::vector<Gltf::MaterialVariant>& variants = characters[i].m_asset.m_materialVariants;
        ASSERT_EQ(variants.size(), 2u);
        EXPECT_EQ(variants[0].m_name, "light");
        EXPECT_EQ(variants[1].m_name, "deep");
        EXPECT_EQ(variants[0].m_material.m_baseColorImage, characters[i].m_asset.m_material.m_baseColorImage);
        EXPECT_EQ(variants[1].m_material.m_baseColorImage, std::optional<std::uint32_t>(3));
        EXPECT_EQ(variants[1].m_material.m_normalImage, characters[i].m_asset.m_material.m_normalImage);
        EXPECT_EQ(variants[1].m_material.m_occlusionImage, characters[i].m_asset.m_material.m_occlusionImage);
        const nlohmann::json& kit = componentOf(characters[i].m_asset.m_rootExtras, "md.CreatorKit");
        EXPECT_EQ(kit.at("outfit"), i);
        EXPECT_EQ(kit.at("skinTint"), 0);
    }
    const nlohmann::json& kit = componentOf(characters[1].m_asset.m_rootExtras, "md.CreatorKit");
    EXPECT_EQ(kit.at("character"), "kit");
    EXPECT_EQ(stringValues(kit.at("skinTints")), (std::vector<std::string>{"light", "deep"}));
    EXPECT_EQ(stringValues(kit.at("skinTintLabels")), (std::vector<std::string>{"light", "Deep"}));
    EXPECT_EQ(stringValues(kit.at("outfits")), (std::vector<std::string>{"red", "blue"}));
    EXPECT_EQ(stringValues(kit.at("variants")), names);
    EXPECT_TRUE(stringValues(kit.at("hairStyles")).empty());
    EXPECT_TRUE(kit.at("hairStyleParts").at("values").empty());
    EXPECT_EQ(kit.at("hairStyle"), 0);
}

TEST_F(CharacterBuilderTest, ACharacterWithOneSkinHasNoMaterialVariants) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "one", "textureSize": 128, "lod": {"lod0Triangles": 2000}})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    EXPECT_TRUE(built.value().m_asset.m_materialVariants.empty());
    EXPECT_EQ(built.value().m_asset.m_images.size(), 3u);
}

constexpr const char* HAIR_SPEC = R"({"formatVersion": 1, "name": "kit", "textureSize": 128,
    "lod": {"lod0Triangles": 20000},
    "creator": {"outfits": [{"name": "tee", "clothing": ["tshirt"]}, {"name": "bare"}],
                "hairStyles": [{"name": "bob", "label": "Bob", "clothing": ["eyebrow001", "bob02"]},
                               {"name": "bald", "clothing": ["eyebrow001"]}]}})";

TEST_F(CharacterBuilderTest, WearsEveryHairStyleOverEachOutfitAsPartsOnlyThatStyleDraws) {
    const auto built = buildCharacters(spec(HAIR_SPEC), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const std::vector<BuiltCharacter>& characters = built.value();
    ASSERT_EQ(characters.size(), 2u);
    const std::vector<std::string> names{"kit-tee", "kit-bare"};
    const std::vector<std::vector<std::string>> garments{{"tshirt", "eyebrow001", "bob02"}, {"eyebrow001", "bob02"}};
    for (std::size_t i = 0; i < names.size(); ++i) {
        EXPECT_EQ(characters[i].m_report.m_name, names[i]);
        std::vector<std::string> worn;
        for (const GarmentRecord& garment : characters[i].m_report.m_garments) {
            worn.push_back(garment.m_id);
        }
        EXPECT_EQ(worn, garments[i]);
        const Gltf::CharacterAsset& asset = characters[i].m_asset;
        ASSERT_EQ(asset.m_parts.size(), 2u);
        EXPECT_EQ(asset.m_parts[0].m_material.m_name, names[i] + "_eyebrow001_material");
        EXPECT_EQ(asset.m_parts[1].m_material.m_name, names[i] + "_bob02_material");
        const nlohmann::json& kit = componentOf(asset.m_rootExtras, "md.CreatorKit");
        EXPECT_EQ(kit.at("outfit"), i);
        EXPECT_EQ(kit.at("hairStyle"), 0);
        EXPECT_EQ(kit.at("hairStyleParts"), (nlohmann::json{{"arrayOf", "integer"}, {"values", {4, 0}}}));
    }
    const nlohmann::json& kit = componentOf(characters[0].m_asset.m_rootExtras, "md.CreatorKit");
    EXPECT_EQ(stringValues(kit.at("hairStyles")), (std::vector<std::string>{"bob", "bald"}));
    EXPECT_EQ(stringValues(kit.at("hairStyleLabels")), (std::vector<std::string>{"Bob", "bald"}));
    EXPECT_EQ(stringValues(kit.at("variants")), names);
}

std::vector<std::array<float, 3>> partPositions(const Gltf::CharacterAsset& asset, std::size_t part) {
    std::vector<std::array<float, 3>> positions;
    for (const std::uint32_t index : asset.m_parts.at(part).m_indices) {
        positions.push_back(asset.m_mesh.m_vertices[index].m_position);
    }
    return positions;
}

TEST_F(CharacterBuilderTest, EachHairStyleIsFittedOverTheOutfitAloneAndNotOverTheOtherStyles) {
    const auto withHair = [](const char* hairStyles) {
        return CharacterBuilderTest::spec(
            std::string(R"({"formatVersion": 1, "name": "kit", "textureSize": 128, "lod": {"lod0Triangles": 60000},
                "creator": {"outfits": [{"name": "tee", "clothing": ["tshirt"]}], "hairStyles": [)") +
            hairStyles + "]}}");
    };
    const auto both = buildCharacter(
        withHair(R"({"name": "bob", "clothing": ["bob02"]}, {"name": "short", "clothing": ["short02"]})"),
        resources(),
        ".");
    const auto alone = buildCharacter(withHair(R"({"name": "short", "clothing": ["short02"]})"), resources(), ".");
    ASSERT_TRUE(both) << both.error().m_message;
    ASSERT_TRUE(alone) << alone.error().m_message;
    ASSERT_EQ(both.value().m_asset.m_parts.size(), 2u);
    ASSERT_EQ(alone.value().m_asset.m_parts.size(), 1u);
    EXPECT_EQ(partPositions(both.value().m_asset, 1), partPositions(alone.value().m_asset, 0));
    EXPECT_EQ(
        componentOf(both.value().m_asset.m_rootExtras, "md.CreatorKit").at("hairStyleParts").at("values"),
        (nlohmann::json{2, 4}));
}

TEST_F(CharacterBuilderTest, RefusesAHairStyleGarmentThatIsNotCutOut) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "kit", "textureSize": 128,
                 "creator": {"hairStyles": [{"name": "odd", "clothing": ["tshirt"]}, {"name": "bald"}]}})"),
        resources(),
        ".");
    ASSERT_FALSE(built);
    EXPECT_EQ(built.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
    EXPECT_NE(built.error().m_message.find("odd"), std::string::npos);
}

TEST_F(CharacterBuilderTest, SkinTintsAndOutfitColoursChangeOnlyTheBaseColour) {
    const auto built = buildCharacters(spec(KIT_SPEC), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const std::vector<BuiltCharacter>& characters = built.value();
    const auto image = [&characters](std::size_t character, std::size_t index) {
        return characters[character].m_asset.m_images.at(index).m_bytes;
    };
    EXPECT_NE(image(0, 0), image(0, 3));
    EXPECT_NE(image(0, 0), image(1, 0));
    EXPECT_EQ(image(0, 1), image(1, 1));
    EXPECT_EQ(image(0, 2), image(1, 2));
}

TEST_F(CharacterBuilderTest, TheScannedSkinReliefChangesOnlyTheNormalMap) {
    const std::filesystem::path directory = std::filesystem::path(MD_TEST_ANNY_MODEL).parent_path();
    auto face = Surface::loadGreyImage(directory / FACE_RELIEF_FILE);
    auto pores = Surface::loadGreyImage(directory / SKIN_PORES_FILE);
    ASSERT_TRUE(face) << face.error().m_message;
    ASSERT_TRUE(pores) << pores.error().m_message;
    BuildResources withRelief = resources();
    withRelief.m_faceRelief = &face.value();
    withRelief.m_skinPores = &pores.value();
    const Character::CharacterSpec hero =
        spec(R"({"formatVersion": 1, "name": "hero", "role": "hero", "textureSize": 2048})");
    const auto plain = buildCharacter(hero, resources(), ".");
    const auto relieved = buildCharacter(hero, withRelief, ".");
    ASSERT_TRUE(plain) << plain.error().m_message;
    ASSERT_TRUE(relieved) << relieved.error().m_message;
    const auto image = [](const BuiltCharacter& built, std::size_t index) {
        return built.m_asset.m_images.at(index).m_bytes;
    };
    EXPECT_EQ(image(plain.value(), 0), image(relieved.value(), 0));
    EXPECT_NE(image(plain.value(), 1), image(relieved.value(), 1));
}

TEST_F(CharacterBuilderTest, NamesWhoseWorkTheCharacterIs) {
    auto pores = Surface::loadGreyImage(
        std::filesystem::path(MD_TEST_ANNY_MODEL).parent_path() / std::filesystem::path(SKIN_PORES_FILE));
    ASSERT_TRUE(pores) << pores.error().m_message;
    BuildResources withPores = resources();
    withPores.m_skinPores = &pores.value();
    const auto creditsWith = [](const BuildResources& from) {
        const auto built =
            buildCharacter(spec(R"({"formatVersion": 1, "name": "probe", "textureSize": 128})"), from, ".");
        return built ? built.value().m_asset.m_assetExtras.at("makersDozen").at("credits") : nlohmann::json();
    };
    const nlohmann::json plain = creditsWith(resources());
    const nlohmann::json scanned = creditsWith(withPores);
    ASSERT_EQ(plain.size(), 1u);
    EXPECT_NE(plain[0].get<std::string>().find("NAVER"), std::string::npos);
    ASSERT_EQ(scanned.size(), 2u);
    EXPECT_EQ(scanned[0], plain[0]);
    EXPECT_NE(scanned[1].get<std::string>().find("Digital Reality Lab"), std::string::npos);
}

TEST_F(CharacterBuilderTest, AnOutfitColourTintsItsGarment) {
    const auto built = buildCharacters(spec(KIT_SPEC), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const auto redness = [&built](std::size_t i) {
        const auto image = Surface::decodeImage(built.value()[i].m_asset.m_images.at(0).m_bytes);
        EXPECT_TRUE(image);
        double red = 0.0;
        double blue = 0.0;
        for (std::size_t texel = 0; image && texel < image.value().m_pixels.size(); texel += 4) {
            red += static_cast<double>(image.value().m_pixels[texel]);
            blue += static_cast<double>(image.value().m_pixels[texel + 2]);
        }
        return red - blue;
    };
    EXPECT_GT(redness(0), redness(1));
}

TEST_F(CharacterBuilderTest, OneCharacterBuildRefusesACreatorWithSeveralChoices) {
    const auto built = buildCharacter(spec(KIT_SPEC), resources(), ".");
    ASSERT_FALSE(built);
    EXPECT_EQ(built.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

TEST_F(CharacterBuilderTest, ACharacterWithoutACreatorHasNoCreatorComponents) {
    const auto built =
        buildCharacter(spec(R"({"formatVersion": 1, "name": "probe", "textureSize": 128})"), resources(), ".");
    ASSERT_TRUE(built) << built.error().m_message;
    EXPECT_TRUE(built.value().m_asset.m_rootExtras.empty());
    EXPECT_TRUE(built.value().m_asset.m_morphTargets.empty());
}

TEST_F(CharacterBuilderTest, RefusesAColourForATexturedGarment) {
    const std::filesystem::path wardrobeDirectory =
        std::filesystem::temp_directory_path() / "md_textured_wardrobe_test";
    std::filesystem::remove_all(wardrobeDirectory);
    std::filesystem::create_directories(wardrobeDirectory);
    for (const char* extension : {".mhclo", ".obj"}) {
        std::filesystem::copy_file(
            std::filesystem::path(MD_TEST_WARDROBE) / (std::string("tshirt") + extension),
            wardrobeDirectory / (std::string("tshirt") + extension));
    }
    ASSERT_TRUE(Common::writeFileText(wardrobeDirectory / "tshirt.mhmat", "name tshirt\ndiffuseTexture tshirt.png\n"));
    Surface::RgbaImage texture;
    texture.m_width = 2;
    texture.m_height = 2;
    texture.m_pixels.assign(16, 200);
    const auto png = Surface::encodePng(texture);
    ASSERT_TRUE(png);
    ASSERT_TRUE(Common::writeFileBytes(wardrobeDirectory / "tshirt.png", png.value()));
    auto wardrobe = Surface::Wardrobe::create(wardrobeDirectory);
    ASSERT_TRUE(wardrobe) << wardrobe.error().m_message;
    BuildResources textured = resources();
    textured.m_wardrobe = wardrobe.value().get();
    const auto built = buildCharacters(
        spec(R"({"formatVersion": 1, "name": "kit", "textureSize": 128,
                 "creator": {"outfits": [{"name": "red", "clothing": ["tshirt"], "colours": {"tshirt": [1, 0, 0]}}]}})"),
        textured,
        ".");
    std::filesystem::remove_all(wardrobeDirectory);
    ASSERT_FALSE(built);
    EXPECT_EQ(built.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
    EXPECT_NE(built.error().m_message.find("tshirt"), std::string::npos);
}

class CharacterBuilderShapeTest : public CharacterBuilderTest {
protected:
    static std::size_t firstPartVertex(const Gltf::CharacterAsset& asset) {
        std::uint32_t first = static_cast<std::uint32_t>(asset.m_mesh.m_vertices.size());
        for (const Gltf::CharacterPart& part : asset.m_parts) {
            first = std::min(first, *std::ranges::min_element(part.m_indices));
        }
        return asset.m_parts.empty() ? 0 : first;
    }

    static std::vector<Common::Vec3d> shaped(const Gltf::CharacterAsset& asset, const std::string& target) {
        const auto morph = std::ranges::find_if(
            asset.m_morphTargets, [&target](const Gltf::MorphTarget& candidate) { return candidate.m_name == target; });
        EXPECT_NE(morph, asset.m_morphTargets.end());
        const Character::Skeleton& skeleton = asset.m_skeleton;
        std::vector<Common::Vec3d> moves(skeleton.m_names.size());
        for (std::size_t bone = 0; bone < moves.size(); ++bone) {
            Common::Vec3d offset{};
            if (const auto extras = asset.m_boneExtras.find(static_cast<std::uint32_t>(bone));
                extras != asset.m_boneExtras.end() && extras->second.contains("junk.components") &&
                extras->second.at("junk.components").contains("md.BoneShape")) {
                const nlohmann::json& shape = componentOf(extras->second, "md.BoneShape");
                const std::vector<std::string> targets = stringValues(shape.at("targets"));
                const auto found = std::ranges::find(targets, target);
                if (found != targets.end()) {
                    const nlohmann::json& value =
                        shape.at("offsets").at("values").at(static_cast<std::size_t>(found - targets.begin()));
                    offset = Common::Vec3d{value[0].get<double>(), value[1].get<double>(), value[2].get<double>()};
                }
            }
            const std::int32_t parent = skeleton.m_parents[bone];
            moves[bone] = parent < 0 ? offset
                                     : moves[static_cast<std::size_t>(parent)] +
                                           skeleton.m_restPoses[static_cast<std::size_t>(parent)].rotation * offset;
        }
        std::vector<Common::Vec3d> positions;
        for (std::size_t vertex = 0; vertex < asset.m_mesh.m_vertices.size(); ++vertex) {
            const Character::MeshVertex& rest = asset.m_mesh.m_vertices[vertex];
            Common::Vec3d position{
                rest.m_position[0] + morph->m_positions[vertex][0],
                rest.m_position[1] + morph->m_positions[vertex][1],
                rest.m_position[2] + morph->m_positions[vertex][2]};
            for (std::size_t influence = 0; influence < rest.m_joints.size(); ++influence) {
                position = position + moves[skeleton.m_joints[rest.m_joints[influence]]] * rest.m_weights[influence];
            }
            positions.push_back(position);
        }
        return positions;
    }

    static double topWithTarget(const Gltf::CharacterAsset& asset, const std::string& target, std::size_t first = 0) {
        const std::vector<Common::Vec3d> positions = shaped(asset, target);
        double top = -1.0e9;
        for (std::size_t vertex = first; vertex < positions.size(); ++vertex) {
            top = std::max(top, positions[vertex].y);
        }
        return top;
    }

    static double top(const Gltf::CharacterAsset& asset, std::size_t first = 0) {
        double highest = -1.0e9;
        for (std::size_t vertex = first; vertex < asset.m_mesh.m_vertices.size(); ++vertex) {
            highest = std::max(highest, static_cast<double>(asset.m_mesh.m_vertices[vertex].m_position[1]));
        }
        return highest;
    }

    [[nodiscard]] double builtTop(double height, const std::string& clothing = "[]", bool partsOnly = false) const {
        const auto built = buildCharacter(
            spec(
                R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "lod": {"lod0Triangles": 2000},
                     "clothing": )" +
                clothing + R"(, "body": {"phenotype": {"height": )" + std::to_string(height) + "}}}"),
            resources(),
            ".");
        EXPECT_TRUE(built) << built.error().m_message;
        if (!built) {
            return 0.0;
        }
        const Gltf::CharacterAsset& asset = built.value().m_asset;
        return top(asset, partsOnly ? firstPartVertex(asset) : 0);
    }
};

constexpr double TOP_TOLERANCE = 0.01;
constexpr float HAIR_SWAY = 0.25f;
constexpr double CUTOUT_TOP_TOLERANCE = 0.002;
constexpr double MEAN_GAP_TO_THE_SHAPED_BODY = 0.0095;

TEST_F(CharacterBuilderShapeTest, EachShapeParameterGetsATargetTowardsEachEnd) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "lod": {"lod0Triangles": 2000},
                 "body": {"phenotype": {"weight": 1.0}}, "creator": {"shape": ["height", "weight"]}})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    ASSERT_EQ(asset.m_morphTargets.size(), 3u);
    EXPECT_EQ(asset.m_morphTargets[0].m_name, "height_raise");
    EXPECT_EQ(asset.m_morphTargets[1].m_name, "height_lower");
    EXPECT_EQ(asset.m_morphTargets[2].m_name, "weight_lower");
    EXPECT_EQ(built.value().m_report.m_morphTargets, 3u);
    const nlohmann::json& shape = componentOf(asset.m_rootExtras, "md.CharacterShape");
    EXPECT_EQ(stringValues(shape.at("parameters")), (std::vector<std::string>{"height", "weight"}));
    EXPECT_EQ(stringValues(shape.at("raiseTargets")), (std::vector<std::string>{"height_raise", ""}));
    EXPECT_EQ(stringValues(shape.at("lowerTargets")), (std::vector<std::string>{"height_lower", "weight_lower"}));
    EXPECT_EQ(shape.at("values").at("arrayOf"), "number");
    EXPECT_DOUBLE_EQ(shape.at("values").at("values")[1].get<double>(), 1.0);
    const nlohmann::json& kit = componentOf(asset.m_rootExtras, "md.CreatorKit");
    EXPECT_TRUE(stringValues(kit.at("skinTints")).empty());
    EXPECT_EQ(stringValues(kit.at("variants")), (std::vector<std::string>{"probe"}));
}

TEST_F(CharacterBuilderShapeTest, RaisingAndLoweringHeightReachTheBodiesBuiltAtEachEnd) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "lod": {"lod0Triangles": 2000},
                 "creator": {"shape": ["height"]}})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    const double tallest = builtTop(1.0);
    const double shortest = builtTop(0.0);
    EXPECT_GT(tallest - top(asset), 0.05);
    EXPECT_GT(top(asset) - shortest, 0.05);
    EXPECT_NEAR(topWithTarget(asset, "height_raise"), tallest, TOP_TOLERANCE);
    EXPECT_NEAR(topWithTarget(asset, "height_lower"), shortest, TOP_TOLERANCE);
}

TEST_F(CharacterBuilderShapeTest, ASliderWithARangeReachesTheBodiesBuiltAtItsEnds) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "lod": {"lod0Triangles": 2000},
                 "body": {"phenotype": {"height": 0.375}},
                 "creator": {"shape": [{"name": "height", "range": [0.25, 0.75]}]}})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    const nlohmann::json& shape = componentOf(asset.m_rootExtras, "md.CharacterShape");
    EXPECT_DOUBLE_EQ(shape.at("values").at("values")[0].get<double>(), 0.25);
    EXPECT_NEAR(topWithTarget(asset, "height_raise"), builtTop(0.75), TOP_TOLERANCE);
    EXPECT_NEAR(topWithTarget(asset, "height_lower"), builtTop(0.25), TOP_TOLERANCE);
}

TEST_F(CharacterBuilderShapeTest, ACutoutGarmentFollowsTheBodyItIsShapedWith) {
    const std::string clothing = R"(["tshirt", "eyebrow001"])";
    const auto built = buildCharacter(
        spec(
            R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "lod": {"lod0Triangles": 2000},
                 "clothing": )" +
            clothing + R"(, "creator": {"shape": ["height"]}})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    ASSERT_EQ(asset.m_parts.size(), 1u);
    const std::size_t brows = firstPartVertex(asset);
    EXPECT_NEAR(topWithTarget(asset, "height_raise"), builtTop(1.0, clothing), TOP_TOLERANCE);
    EXPECT_NEAR(topWithTarget(asset, "height_raise", brows), builtTop(1.0, clothing, true), CUTOUT_TOP_TOLERANCE);
    EXPECT_NEAR(topWithTarget(asset, "height_lower", brows), builtTop(0.0, clothing, true), CUTOUT_TOP_TOLERANCE);
}

TEST_F(CharacterBuilderShapeTest, AGarmentWornAfterACutoutFollowsTheBodyItIsShapedWith) {
    const std::string clothing = R"(["eyebrow001", "tshirt"])";
    const auto built = buildCharacter(
        spec(
            R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "lod": {"lod0Triangles": 2000},
                 "clothing": )" +
            clothing + R"(, "creator": {"shape": ["height"]}})"),
        resources(),
        ".");
    const auto tallest = buildCharacter(
        spec(
            R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "lod": {"lod0Triangles": 2000},
                 "clothing": )" +
            clothing + R"(, "body": {"phenotype": {"height": 1.0}}})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    ASSERT_TRUE(tallest) << tallest.error().m_message;
    const std::vector<Common::Vec3d> raised = shaped(built.value().m_asset, "height_raise");
    const Gltf::CharacterAsset& reference = tallest.value().m_asset;
    const std::size_t atlased = firstPartVertex(built.value().m_asset);
    const std::size_t referenceAtlased = firstPartVertex(reference);
    double gaps = 0.0;
    for (std::size_t vertex = 0; vertex < atlased; ++vertex) {
        double nearest = std::numeric_limits<double>::max();
        for (std::size_t other = 0; other < referenceAtlased; ++other) {
            const std::array<float, 3>& position = reference.m_mesh.m_vertices[other].m_position;
            nearest = std::min(nearest, length(raised[vertex] - Common::Vec3d{position[0], position[1], position[2]}));
        }
        gaps += nearest;
    }
    EXPECT_LT(gaps / static_cast<double>(atlased), MEAN_GAP_TO_THE_SHAPED_BODY);
}

std::unique_ptr<Surface::Wardrobe> hairWardrobe(const Surface::Wardrobe& wardrobe, std::optional<float> sway) {
    Surface::Garment hair = *wardrobe.find("bob02");
    hair.m_swayStiffness = sway;
    auto built = Surface::Wardrobe::fromGarments({hair});
    EXPECT_TRUE(built) << built.error().m_message;
    return std::move(built).value();
}

std::vector<std::uint32_t> swayBones(const Gltf::CharacterAsset& asset) {
    std::vector<std::uint32_t> bones;
    for (std::size_t bone = 0; bone < asset.m_skeleton.m_names.size(); ++bone) {
        if (asset.m_skeleton.m_names[bone].starts_with("bob02_guide")) {
            bones.push_back(static_cast<std::uint32_t>(bone));
        }
    }
    return bones;
}

TEST_F(CharacterBuilderShapeTest, HangsGuideChainsFromTheHeadForAGarmentThatSways) {
    const std::unique_ptr<Surface::Wardrobe> wardrobe = hairWardrobe(*m_wardrobe, HAIR_SWAY);
    BuildResources withHair = resources();
    withHair.m_wardrobe = wardrobe.get();
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "rig": "light", "clothing": ["bob02"]})"),
        withHair,
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const Gltf::CharacterAsset& asset = built.value().m_asset;
    const std::vector<std::uint32_t> bones = swayBones(asset);
    ASSERT_FALSE(bones.empty());
    const auto head = static_cast<std::uint32_t>(
        std::ranges::find(asset.m_skeleton.m_names, "head") - asset.m_skeleton.m_names.begin());
    std::size_t roots = 0;
    const float damping = *m_wardrobe->find("bob02")->m_swayDamping;
    for (const std::uint32_t bone : bones) {
        const bool joint = std::ranges::find(asset.m_skeleton.m_joints, bone) != asset.m_skeleton.m_joints.end();
        if (asset.m_skeleton.m_parents[bone] == static_cast<std::int32_t>(head)) {
            ++roots;
            EXPECT_FALSE(joint);
            const nlohmann::json& chain = asset.m_boneExtras.at(bone).at("junk.springChain");
            EXPECT_FLOAT_EQ(chain.at("stiffness").get<float>(), HAIR_SWAY);
            EXPECT_FLOAT_EQ(chain.at("drag").get<float>(), *m_wardrobe->find("bob02")->m_swayDrag);
            EXPECT_FLOAT_EQ(chain.at("damping").get<float>(), damping);
            EXPECT_FLOAT_EQ(chain.at("gravityScale").get<float>(), *m_wardrobe->find("bob02")->m_swayGravity);
        } else {
            EXPECT_TRUE(joint);
            EXPECT_FALSE(asset.m_boneExtras.contains(bone));
        }
    }
    EXPECT_GT(roots, 1u);
    EXPECT_LE(roots, *m_wardrobe->find("bob02")->m_swayGuides);
    const nlohmann::json& colliders = asset.m_boneExtras.at(head).at("junk.springColliders");
    ASSERT_EQ(colliders.size(), 1u);
    EXPECT_EQ(colliders[0].at("shape"), "sphere");
    EXPECT_GT(colliders[0].at("radius").get<double>(), 0.05);
    EXPECT_EQ(colliders[0].at("center").size(), 3u);
    std::size_t swaying = 0;
    for (std::size_t vertex = firstPartVertex(asset); vertex < asset.m_mesh.m_vertices.size(); ++vertex) {
        const Character::MeshVertex& meshVertex = asset.m_mesh.m_vertices[vertex];
        for (std::size_t influence = 0; influence < meshVertex.m_joints.size(); ++influence) {
            if (meshVertex.m_weights[influence] > 0.0f &&
                std::ranges::find(bones, asset.m_skeleton.m_joints[meshVertex.m_joints[influence]]) != bones.end()) {
                ++swaying;
                break;
            }
        }
    }
    EXPECT_GT(swaying, 0u);
}

TEST_F(CharacterBuilderShapeTest, AGarmentThatDoesNotSwayGetsNoChains) {
    const std::unique_ptr<Surface::Wardrobe> wardrobe = hairWardrobe(*m_wardrobe, std::nullopt);
    BuildResources withHair = resources();
    withHair.m_wardrobe = wardrobe.get();
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "rig": "light", "clothing": ["bob02"]})"),
        withHair,
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    EXPECT_TRUE(swayBones(built.value().m_asset).empty());
    for (const auto& [bone, extras] : built.value().m_asset.m_boneExtras) {
        EXPECT_FALSE(extras.contains("junk.springChain")) << bone;
        EXPECT_FALSE(extras.contains("junk.springColliders")) << bone;
    }
}

std::unique_ptr<Surface::Wardrobe> changedBob(
    const Surface::Wardrobe& wardrobe,
    const std::function<void(Surface::Garment&)>& change) {
    Surface::Garment hair = *wardrobe.find("bob02");
    change(hair);
    auto built = Surface::Wardrobe::fromGarments({hair});
    EXPECT_TRUE(built) << built.error().m_message;
    return std::move(built).value();
}

TEST_F(CharacterBuilderShapeTest, WritesAChainsDampingAndGravityOnlyWhenItsGarmentGivesThemAndADefaultDrag) {
    const std::unique_ptr<Surface::Wardrobe> wardrobe = changedBob(*m_wardrobe, [](Surface::Garment& hair) {
        hair.m_swayDamping.reset();
        hair.m_swayGravity.reset();
        hair.m_swayDrag.reset();
    });
    BuildResources withHair = resources();
    withHair.m_wardrobe = wardrobe.get();
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "rig": "light", "clothing": ["bob02"]})"),
        withHair,
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    std::size_t chains = 0;
    for (const auto& [bone, extras] : built.value().m_asset.m_boneExtras) {
        if (extras.contains("junk.springChain")) {
            ++chains;
            EXPECT_FALSE(extras.at("junk.springChain").contains("damping")) << bone;
            EXPECT_FALSE(extras.at("junk.springChain").contains("gravityScale")) << bone;
            EXPECT_FLOAT_EQ(extras.at("junk.springChain").at("drag").get<float>(), 5.0f) << bone;
        }
    }
    EXPECT_GT(chains, 0u);
}

TEST_F(CharacterBuilderShapeTest, LiftsStrayStrandsAwayFromTheHairOfAMessyStyle) {
    const auto meanGap = [&](float messiness) {
        const std::unique_ptr<Surface::Wardrobe> wardrobe =
            changedBob(*m_wardrobe, [&](Surface::Garment& hair) { hair.m_messiness = messiness; });
        BuildResources withHair = resources();
        withHair.m_wardrobe = wardrobe.get();
        const auto built = buildCharacter(
            spec(R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "rig": "light", "clothing": ["bob02"],
                "shading": {"hairStrands": true}})"),
            withHair,
            ".");
        EXPECT_TRUE(built) << built.error().m_message;
        const Gltf::CharacterAsset& asset = built.value().m_asset;
        const Gltf::CharacterPart& shell = asset.m_parts[0];
        const Gltf::CharacterPart& outer = asset.m_parts.back();
        EXPECT_EQ(outer.m_material.m_name, "probe_bob02_strands_material");
        const std::vector<std::uint32_t> shellVertices = verticesOf(shell.m_indices);
        double gaps = 0.0;
        const std::vector<std::uint32_t> cardVertices = verticesOf(outer.m_indices);
        for (const std::uint32_t vertex : cardVertices) {
            const std::array<float, 3>& card = asset.m_mesh.m_vertices[vertex].m_position;
            double nearest = std::numeric_limits<double>::max();
            for (const std::uint32_t other : shellVertices) {
                const std::array<float, 3>& point = asset.m_mesh.m_vertices[other].m_position;
                nearest = std::min(
                    nearest,
                    static_cast<double>(std::hypot(card[0] - point[0], card[1] - point[1], card[2] - point[2])));
            }
            gaps += nearest;
        }
        return gaps / static_cast<double>(cardVertices.size());
    };
    EXPECT_GT(meanGap(1.0f), meanGap(0.0f) + 0.001);
}

TEST_F(CharacterBuilderShapeTest, AGarmentThatSwaysFollowsTheBodyItIsShapedWith) {
    const std::unique_ptr<Surface::Wardrobe> wardrobe = hairWardrobe(*m_wardrobe, HAIR_SWAY);
    BuildResources withHair = resources();
    withHair.m_wardrobe = wardrobe.get();
    const std::string body = R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "rig": "light",
                                 "lod": {"lod0Triangles": 2000}, "clothing": ["bob02"], )";
    const auto built = buildCharacter(spec(body + R"("creator": {"shape": ["height"]}})"), withHair, ".");
    const auto tallest = buildCharacter(spec(body + R"("body": {"phenotype": {"height": 1.0}}})"), withHair, ".");
    ASSERT_TRUE(built) << built.error().m_message;
    ASSERT_TRUE(tallest) << tallest.error().m_message;
    const std::vector<Common::Vec3d> raised = shaped(built.value().m_asset, "height_raise");
    double lowest = 1.0e9;
    for (std::size_t vertex = firstPartVertex(built.value().m_asset); vertex < raised.size(); ++vertex) {
        lowest = std::min(lowest, raised[vertex].y);
    }
    const Gltf::CharacterAsset& reference = tallest.value().m_asset;
    double referenceLowest = 1.0e9;
    for (std::size_t vertex = firstPartVertex(reference); vertex < reference.m_mesh.m_vertices.size(); ++vertex) {
        referenceLowest =
            std::min(referenceLowest, static_cast<double>(reference.m_mesh.m_vertices[vertex].m_position[1]));
    }
    EXPECT_NEAR(lowest, referenceLowest, CUTOUT_TOP_TOLERANCE);
}

TEST_F(CharacterBuilderShapeTest, BoneOffsetsSitBesideTheRagdollComponents) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "textureSize": 128, "lod": {"lod0Triangles": 2000},
                 "creator": {"shape": ["height"]}})"),
        resources(),
        ".");
    ASSERT_TRUE(built) << built.error().m_message;
    std::size_t shaped = 0;
    std::size_t shapedRagdollBodies = 0;
    for (const auto& [bone, extras] : built.value().m_asset.m_boneExtras) {
        const nlohmann::json& components = extras.at("junk.components");
        if (components.contains("md.BoneShape")) {
            ++shaped;
            shapedRagdollBodies += components.contains("md.RagdollBody") ? 1u : 0u;
        }
    }
    EXPECT_GT(shaped, 10u);
    EXPECT_EQ(shapedRagdollBodies, built.value().m_report.m_ragdollBodies);
}

class CharacterBuilderClipTest : public CharacterBuilderTest {
protected:
    void SetUp() override {
        CharacterBuilderTest::SetUp();
        m_directory =
            std::filesystem::temp_directory_path() /
            ("md-build-clip-test-" + std::string(testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::create_directories(m_directory);
    }

    void TearDown() override {
        std::filesystem::remove_all(m_directory);
    }

    /// Writes a clip named `name` in which the canonical body holds its rest pose and slides 0.3 m forward.
    void writeClip(const std::string& file, const std::string& name, const std::string& terms = "") const {
        auto canonical = Motion::canonicalSkeleton(*m_model);
        ASSERT_TRUE(canonical) << canonical.error().m_message;
        Motion::MotionClip clip;
        clip.m_name = name;
        clip.m_skeleton = canonical.value();
        clip.m_provenance =
            Motion::ClipProvenance{"cmu", "16_15", "CMU", "CMU Graphics Lab Motion Capture Database", terms};
        for (std::size_t frame = 0; frame < 4; ++frame) {
            Common::Vec3d root = clip.m_skeleton.m_rest[0].translation;
            root.z += 0.1 * static_cast<double>(frame);
            clip.m_rootPositions.push_back(root);
            for (const Common::RigidTransform& rest : clip.m_skeleton.m_rest) {
                clip.m_rotations.push_back(rest.rotation);
            }
            clip.m_contacts.push_back({false, false, false, false});
        }
        ASSERT_TRUE(Common::writeFileText(m_directory / file, Motion::writeClipJson(clip)));
    }

    std::filesystem::path m_directory;
};

TEST_F(CharacterBuilderClipTest, FitsEachClipAsAnAnimationAndRecordsItsLicence) {
    writeClip("walk.clip.json", "walk");
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "clips": ["walk.clip.json"]})"), resources(), m_directory);
    ASSERT_TRUE(built) << built.error().m_message;
    const auto& animations = built.value().m_asset.m_animations;
    ASSERT_EQ(animations.size(), 1u);
    EXPECT_EQ(animations[0].m_name, "walk");
    EXPECT_EQ(animations[0].m_tracks[0].m_translationTimes.size(), 2u);
    EXPECT_FLOAT_EQ(
        animations[0].m_tracks[0].m_translationTimes.back(), static_cast<float>(3.0 * Motion::DATASET_FRAME_SECONDS));
    const BuildReport& report = built.value().m_report;
    ASSERT_EQ(report.m_clips.size(), 1u);
    EXPECT_EQ(report.m_clips[0].m_licence, "CMU");
    EXPECT_EQ(report.m_clips[0].m_frames, 4u);
    EXPECT_NEAR(report.m_clips[0].m_seconds, 3.0 * Motion::DATASET_FRAME_SECONDS, 1e-12);
    EXPECT_EQ(reportJson(report)["clips"][0]["take"], "16_15");
    EXPECT_EQ(built.value().m_asset.m_assetExtras["makersDozen"]["clips"][0]["licence"], "CMU");
    EXPECT_TRUE(Gltf::writeCharacterGlb(built.value().m_asset));
}

TEST_F(CharacterBuilderClipTest, SamplesAKeyedClipOnTheCanonicalSkeleton) {
    ASSERT_TRUE(Common::writeFileText(m_directory / "nod.keys.json", R"({
        "formatVersion": 1,
        "name": "nod",
        "provenance": {"source": "MakersDozen", "take": "hand keyed", "licence": "MIT"},
        "keys": [
            {"time": 0, "bones": {}},
            {"time": 0.5, "bones": {"head": [["x", 20]]}},
            {"time": 1, "bones": {}}
        ]
    })"));
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "clips": ["nod.keys.json"]})"), resources(), m_directory);
    ASSERT_TRUE(built) << built.error().m_message;
    const auto& animations = built.value().m_asset.m_animations;
    ASSERT_EQ(animations.size(), 1u);
    EXPECT_EQ(animations[0].m_name, "nod");
    const std::size_t frames = static_cast<std::size_t>(std::lround(1.0 / Motion::DATASET_FRAME_SECONDS)) + 1;
    EXPECT_FLOAT_EQ(animations[0].m_tracks[0].m_rotationTimes.back(), 1.0f);
    const BuildReport& report = built.value().m_report;
    ASSERT_EQ(report.m_clips.size(), 1u);
    EXPECT_EQ(report.m_clips[0].m_licence, "MIT");
    EXPECT_EQ(report.m_clips[0].m_frames, frames);
    EXPECT_LT(report.m_clips[0].m_footDrift, 0.01);
}

TEST_F(CharacterBuilderClipTest, RefusesAKeyedClipThatTurnsAMissingBone) {
    ASSERT_TRUE(Common::writeFileText(m_directory / "bad.keys.json", R"({
        "formatVersion": 1,
        "name": "bad",
        "provenance": {"source": "MakersDozen", "take": "hand keyed", "licence": "MIT"},
        "keys": [{"time": 0, "bones": {"tail": [["x", 20]]}}, {"time": 1, "bones": {}}]
    })"));
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "clips": ["bad.keys.json"]})"), resources(), m_directory);
    ASSERT_FALSE(built);
}

TEST_F(CharacterBuilderClipTest, RefusesAMissingClip) {
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "clips": ["absent.clip.json"]})"), resources(), m_directory);
    ASSERT_FALSE(built);
}

TEST_F(CharacterBuilderClipTest, AReleaseRefusesClipsForShowingsOrStillWaitingForConsent) {
    const auto probe = spec(R"({"formatVersion": 1, "name": "probe", "clips": ["walk.clip.json"]})");
    for (const std::string terms : {"demo", "pending"}) {
        SCOPED_TRACE(terms);
        writeClip("walk.clip.json", "stroll", terms);
        const auto refused = buildCharacter(probe, resources(), m_directory, BuildOptions{.m_release = true});
        ASSERT_FALSE(refused);
        EXPECT_EQ(refused.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
        EXPECT_NE(refused.error().m_message.find("stroll"), std::string::npos) << refused.error().m_message;
        EXPECT_NE(refused.error().m_message.find(terms), std::string::npos) << refused.error().m_message;
        const auto shown = buildCharacter(probe, resources(), m_directory);
        ASSERT_TRUE(shown) << shown.error().m_message;
        EXPECT_EQ(shown.value().m_asset.m_assetExtras["makersDozen"]["clips"][0]["terms"], terms);
    }
}

TEST_F(CharacterBuilderClipTest, AReleaseTakesClipsThatMayBeReleased) {
    const auto probe = spec(R"({"formatVersion": 1, "name": "probe", "clips": ["walk.clip.json"]})");
    for (const std::string terms : {"", "release"}) {
        writeClip("walk.clip.json", "stroll", terms);
        const auto built = buildCharacter(probe, resources(), m_directory, BuildOptions{.m_release = true});
        EXPECT_TRUE(built) << built.error().m_message;
    }
}

TEST_F(CharacterBuilderClipTest, RefusesTwoClipsWithOneName) {
    writeClip("a.clip.json", "walk");
    writeClip("b.clip.json", "walk");
    const auto built = buildCharacter(
        spec(R"({"formatVersion": 1, "name": "probe", "clips": ["a.clip.json", "b.clip.json"]})"),
        resources(),
        m_directory);
    ASSERT_FALSE(built);
    EXPECT_EQ(built.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

}  // namespace
}  // namespace MakersDozen::Tools::Build
