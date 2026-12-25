#include <cgltf.h>
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstring>
#include <numbers>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Gltf/CharacterGltf.h"

namespace MakersDozen::Tools::Gltf {
namespace {

constexpr float TOLERANCE = 1.0e-5f;

using Common::Mat3d;
using Common::Quatd;
using Common::RigidTransform;
using Common::Vec3d;

class ParsedGlb final {
public:
    explicit ParsedGlb(const std::vector<std::byte>& bytes) : m_bytes(bytes) {
        cgltf_options options{};
        m_result = cgltf_parse(&options, m_bytes.data(), m_bytes.size(), &m_data);
        if (m_result == cgltf_result_success) {
            m_result = cgltf_load_buffers(&options, m_data, nullptr);
        }
        if (m_result == cgltf_result_success) {
            m_result = cgltf_validate(m_data);
        }
    }

    ~ParsedGlb() {
        cgltf_free(m_data);
    }

    ParsedGlb(const ParsedGlb&) = delete;
    ParsedGlb& operator=(const ParsedGlb&) = delete;

    [[nodiscard]] cgltf_result result() const noexcept {
        return m_result;
    }

    [[nodiscard]] const cgltf_data& data() const noexcept {
        return *m_data;
    }

    [[nodiscard]] const cgltf_node* node(const std::string& name) const {
        for (std::size_t i = 0; i < m_data->nodes_count; ++i) {
            if (m_data->nodes[i].name != nullptr && name == m_data->nodes[i].name) {
                return &m_data->nodes[i];
            }
        }
        return nullptr;
    }

private:
    std::vector<std::byte> m_bytes;
    cgltf_data* m_data = nullptr;
    cgltf_result m_result = cgltf_result_success;
};

Mat3d rotationAboutZ(double radians) {
    Mat3d rotation;
    rotation.m = {
        {{std::cos(radians), -std::sin(radians), 0.0}, {std::sin(radians), std::cos(radians), 0.0}, {0.0, 0.0, 1.0}}};
    return rotation;
}

Gltf::CharacterAsset smallCharacter() {
    CharacterAsset asset;
    asset.m_name = "probe";
    asset.m_skeleton.m_names = {"root", "spine", "head"};
    asset.m_skeleton.m_parents = {-1, 0, 1};
    asset.m_skeleton.m_restPoses = {
        RigidTransform{Mat3d{}, Vec3d{0.0, 1.0, 0.0}},
        RigidTransform{rotationAboutZ(std::numbers::pi / 2.0), Vec3d{0.0, 1.5, 0.0}},
        RigidTransform{rotationAboutZ(std::numbers::pi / 2.0), Vec3d{0.0, 1.75, 0.25}}};
    asset.m_skeleton.m_joints = {0, 2};
    Character::MeshVertex a;
    a.m_position = {0.0f, 0.0f, 0.0f};
    Character::MeshVertex b;
    b.m_position = {1.0f, 0.0f, 0.0f};
    b.m_joints = {1, 0, 0, 0};
    Character::MeshVertex c;
    c.m_position = {0.0f, 2.0f, -0.5f};
    c.m_joints = {0, 1, 0, 0};
    c.m_weights = {0.75f, 0.25f, 0.0f, 0.0f};
    c.m_uv = {0.5f, 0.25f};
    asset.m_mesh.m_vertices = {a, b, c};
    asset.m_mesh.m_indices = {0, 1, 2};
    asset.m_material.m_name = "probe_skin";
    asset.m_material.m_roughnessFactor = 0.5f;
    asset.m_images.push_back(PngImage{"albedo", {std::byte{0x89}, std::byte{'P'}, std::byte{'N'}, std::byte{'G'}}});
    asset.m_material.m_baseColorImage = 0;
    asset.m_boneExtras[1] = nlohmann::json{{"junk.components", {{"md.RagdollBody", {{"mass", 4.5}}}}}};
    return asset;
}

TEST(CharacterGltfTest, WritesAValidGlbThatAStandardReaderLoads) {
    const auto glb = writeCharacterGlb(smallCharacter());
    ASSERT_TRUE(glb) << glb.error().m_message;
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    EXPECT_EQ(parsed.data().file_type, cgltf_file_type_glb);
    EXPECT_EQ(parsed.data().meshes_count, 1u);
    EXPECT_EQ(parsed.data().skins_count, 1u);
    ASSERT_EQ(parsed.data().images_count, 1u);
    EXPECT_EQ(std::string(parsed.data().images[0].mime_type), "image/png");
    EXPECT_EQ(parsed.data().images[0].buffer_view->size, 4u);
}

TEST(CharacterGltfTest, BoneLocalTransformsComposeToTheRestPoses) {
    const auto glb = writeCharacterGlb(smallCharacter());
    ASSERT_TRUE(glb);
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    const cgltf_node* head = parsed.node("head");
    ASSERT_NE(head, nullptr);
    ASSERT_NE(head->parent, nullptr);
    EXPECT_EQ(std::string(head->parent->name), "spine");
    EXPECT_EQ(std::string(head->parent->parent->name), "root");
    EXPECT_EQ(std::string(head->parent->parent->parent->name), "probe");
    float world[16];
    cgltf_node_transform_world(head, world);
    EXPECT_NEAR(world[12], 0.0f, TOLERANCE);
    EXPECT_NEAR(world[13], 1.75f, TOLERANCE);
    EXPECT_NEAR(world[14], 0.25f, TOLERANCE);
    EXPECT_NEAR(world[0], 0.0f, TOLERANCE);
    EXPECT_NEAR(world[1], 1.0f, TOLERANCE);
    EXPECT_NEAR(head->translation[0], 0.25f, TOLERANCE);
    EXPECT_NEAR(head->translation[1], 0.0f, TOLERANCE);
}

TEST(CharacterGltfTest, InverseBindMatricesUndoEachJointsRestPose) {
    const auto glb = writeCharacterGlb(smallCharacter());
    ASSERT_TRUE(glb);
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    const cgltf_skin& skin = parsed.data().skins[0];
    ASSERT_EQ(skin.joints_count, 2u);
    EXPECT_EQ(std::string(skin.joints[1]->name), "head");
    for (std::size_t joint = 0; joint < skin.joints_count; ++joint) {
        float world[16];
        float inverseBind[16];
        cgltf_node_transform_world(skin.joints[joint], world);
        ASSERT_TRUE(cgltf_accessor_read_float(skin.inverse_bind_matrices, joint, inverseBind, 16));
        for (std::size_t row = 0; row < 4; ++row) {
            for (std::size_t column = 0; column < 4; ++column) {
                float product = 0.0f;
                for (std::size_t k = 0; k < 4; ++k) {
                    product += world[k * 4 + row] * inverseBind[column * 4 + k];
                }
                EXPECT_NEAR(product, row == column ? 1.0f : 0.0f, TOLERANCE) << joint << ":" << row << column;
            }
        }
    }
}

TEST(CharacterGltfTest, VertexAttributesRoundTrip) {
    const auto glb = writeCharacterGlb(smallCharacter());
    ASSERT_TRUE(glb);
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    const cgltf_primitive& primitive = parsed.data().meshes[0].primitives[0];
    const cgltf_accessor* weights = nullptr;
    const cgltf_accessor* joints = nullptr;
    const cgltf_accessor* positions = nullptr;
    for (std::size_t i = 0; i < primitive.attributes_count; ++i) {
        switch (primitive.attributes[i].type) {
            case cgltf_attribute_type_weights:
                weights = primitive.attributes[i].data;
                break;
            case cgltf_attribute_type_joints:
                joints = primitive.attributes[i].data;
                break;
            case cgltf_attribute_type_position:
                positions = primitive.attributes[i].data;
                break;
            default:
                break;
        }
    }
    ASSERT_TRUE(weights && joints && positions);
    EXPECT_EQ(joints->component_type, cgltf_component_type_r_16u);
    float weight[4];
    ASSERT_TRUE(cgltf_accessor_read_float(weights, 2, weight, 4));
    EXPECT_FLOAT_EQ(weight[0], 0.75f);
    cgltf_uint joint[4];
    ASSERT_TRUE(cgltf_accessor_read_uint(joints, 2, joint, 4));
    EXPECT_EQ(joint[1], 1u);
    EXPECT_FLOAT_EQ(positions->max[1], 2.0f);
    EXPECT_FLOAT_EQ(positions->min[2], -0.5f);
    EXPECT_EQ(cgltf_accessor_read_index(primitive.indices, 2), 2u);
}

TEST(CharacterGltfTest, BoneExtrasAreWrittenOnTheirNode) {
    const auto glb = writeCharacterGlb(smallCharacter());
    ASSERT_TRUE(glb);
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    const cgltf_node* spine = parsed.node("spine");
    ASSERT_NE(spine, nullptr);
    ASSERT_NE(spine->extras.data, nullptr);
    const nlohmann::json extras = nlohmann::json::parse(spine->extras.data);
    EXPECT_DOUBLE_EQ(extras["junk.components"]["md.RagdollBody"]["mass"].get<double>(), 4.5);
    EXPECT_EQ(parsed.node("head")->extras.data, nullptr);
}

TEST(CharacterGltfTest, MeshExtrasAreWrittenOnTheMesh) {
    CharacterAsset asset = smallCharacter();
    asset.m_meshExtras = nlohmann::json{{"junk.lod.levels", 3}};
    const auto glb = writeCharacterGlb(asset);
    ASSERT_TRUE(glb);
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    const cgltf_extras& meshExtras = parsed.data().meshes[0].extras;
    cgltf_size size = 0;
    ASSERT_EQ(cgltf_copy_extras_json(&parsed.data(), &meshExtras, nullptr, &size), cgltf_result_success);
    std::string text(size, '\0');
    ASSERT_EQ(cgltf_copy_extras_json(&parsed.data(), &meshExtras, text.data(), &size), cgltf_result_success);
    EXPECT_EQ(nlohmann::json::parse(text.c_str())["junk.lod.levels"], 3);
}

const cgltf_accessor* targetAttribute(const cgltf_morph_target& target, cgltf_attribute_type type) {
    for (std::size_t i = 0; i < target.attributes_count; ++i) {
        if (target.attributes[i].type == type) {
            return target.attributes[i].data;
        }
    }
    return nullptr;
}

CharacterAsset characterWithMorphTargets() {
    CharacterAsset asset = smallCharacter();
    asset.m_meshExtras = nlohmann::json{{"junk.lod.levels", 2}};
    asset.m_morphTargets.push_back(MorphTarget{
        .m_name = "taller",
        .m_positions = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.5f, 0.0f}, {0.0f, 0.25f, -0.125f}},
        .m_normals = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.5f}}});
    asset.m_morphTargets.push_back(MorphTarget{
        .m_name = "wider",
        .m_positions = {{-0.5f, 0.0f, 0.0f}, {0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}},
        .m_normals = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}}});
    return asset;
}

TEST(CharacterGltfTest, MorphTargetsRoundTripWithTheirNames) {
    const auto glb = writeCharacterGlb(characterWithMorphTargets());
    ASSERT_TRUE(glb) << glb.error().m_message;
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    const cgltf_mesh& mesh = parsed.data().meshes[0];
    ASSERT_EQ(mesh.primitives[0].targets_count, 2u);
    ASSERT_EQ(mesh.target_names_count, 2u);
    EXPECT_EQ(std::string(mesh.target_names[0]), "taller");
    EXPECT_EQ(std::string(mesh.target_names[1]), "wider");
    ASSERT_EQ(mesh.weights_count, 2u);
    EXPECT_EQ(mesh.weights[0], 0.0f);
    EXPECT_EQ(mesh.weights[1], 0.0f);
    const cgltf_accessor* taller = targetAttribute(mesh.primitives[0].targets[0], cgltf_attribute_type_position);
    const cgltf_accessor* tallerNormals = targetAttribute(mesh.primitives[0].targets[0], cgltf_attribute_type_normal);
    ASSERT_TRUE(taller && tallerNormals);
    float offset[3];
    ASSERT_TRUE(cgltf_accessor_read_float(taller, 2, offset, 3));
    EXPECT_FLOAT_EQ(offset[1], 0.25f);
    EXPECT_FLOAT_EQ(offset[2], -0.125f);
    ASSERT_TRUE(cgltf_accessor_read_float(tallerNormals, 2, offset, 3));
    EXPECT_FLOAT_EQ(offset[2], 0.5f);
    ASSERT_TRUE(taller->has_min && taller->has_max);
    EXPECT_FLOAT_EQ(taller->max[1], 0.5f);
    EXPECT_FLOAT_EQ(taller->min[1], 0.0f);
    EXPECT_FLOAT_EQ(taller->min[2], -0.125f);
    const cgltf_accessor* wider = targetAttribute(mesh.primitives[0].targets[1], cgltf_attribute_type_position);
    ASSERT_NE(wider, nullptr);
    EXPECT_FLOAT_EQ(wider->min[0], -0.5f);
    EXPECT_FLOAT_EQ(wider->max[0], 0.5f);
}

TEST(CharacterGltfTest, MorphTargetNamesJoinTheMeshExtras) {
    const auto glb = writeCharacterGlb(characterWithMorphTargets());
    ASSERT_TRUE(glb);
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    const cgltf_extras& meshExtras = parsed.data().meshes[0].extras;
    cgltf_size size = 0;
    ASSERT_EQ(cgltf_copy_extras_json(&parsed.data(), &meshExtras, nullptr, &size), cgltf_result_success);
    std::string text(size, '\0');
    ASSERT_EQ(cgltf_copy_extras_json(&parsed.data(), &meshExtras, text.data(), &size), cgltf_result_success);
    const nlohmann::json extras = nlohmann::json::parse(text.c_str());
    EXPECT_EQ(extras["junk.lod.levels"], 2);
    EXPECT_EQ(extras["targetNames"], (nlohmann::json{"taller", "wider"}));
}

TEST(CharacterGltfTest, MeshWithoutMorphTargetsHasNoTargets) {
    const auto glb = writeCharacterGlb(smallCharacter());
    ASSERT_TRUE(glb);
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    EXPECT_EQ(parsed.data().meshes[0].primitives[0].targets_count, 0u);
    EXPECT_EQ(parsed.data().meshes[0].weights_count, 0u);
}

TEST(CharacterGltfTest, RefusesMorphTargetsWithoutAnOffsetPerVertexOrAName) {
    CharacterAsset shortOffsets = characterWithMorphTargets();
    shortOffsets.m_morphTargets[1].m_normals.pop_back();
    EXPECT_FALSE(writeCharacterGlb(shortOffsets));
    CharacterAsset unnamed = characterWithMorphTargets();
    unnamed.m_morphTargets[0].m_name.clear();
    EXPECT_FALSE(writeCharacterGlb(unnamed));
    CharacterAsset twice = characterWithMorphTargets();
    twice.m_morphTargets[1].m_name = "taller";
    const auto glb = writeCharacterGlb(twice);
    ASSERT_FALSE(glb);
    EXPECT_EQ(glb.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

TEST(CharacterGltfTest, RefusesAVertexWeightedToAJointTheSkinLacks) {
    CharacterAsset asset = smallCharacter();
    asset.m_mesh.m_vertices[0].m_joints[0] = 2;
    const auto glb = writeCharacterGlb(asset);
    ASSERT_FALSE(glb);
    EXPECT_EQ(glb.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

TEST(CharacterGltfTest, RefusesABoneBeforeItsParent) {
    CharacterAsset asset = smallCharacter();
    asset.m_skeleton.m_parents = {-1, 2, 0};
    EXPECT_FALSE(writeCharacterGlb(asset));
}

TEST(CharacterGltfTest, RefusesAMissingImage) {
    CharacterAsset asset = smallCharacter();
    asset.m_material.m_normalImage = 3;
    EXPECT_FALSE(writeCharacterGlb(asset));
}

CharacterAsset characterWithAPart() {
    CharacterAsset asset = characterWithMorphTargets();
    asset.m_images.push_back(PngImage{"hair", {std::byte{0x89}, std::byte{'P'}, std::byte{'N'}, std::byte{'G'}}});
    CharacterPart hair;
    hair.m_indices = {2, 1, 0};
    hair.m_material.m_name = "probe_hair";
    hair.m_material.m_baseColorImage = 1;
    hair.m_material.m_cutout = true;
    asset.m_parts.push_back(hair);
    return asset;
}

TEST(CharacterGltfTest, APartIsAPrimitiveOverTheSameVerticesAndTargetsWithItsOwnIndicesAndMaterial) {
    const auto glb = writeCharacterGlb(characterWithAPart());
    ASSERT_TRUE(glb) << glb.error().m_message;
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    const cgltf_mesh& mesh = parsed.data().meshes[0];
    ASSERT_EQ(mesh.primitives_count, 2u);
    const cgltf_primitive& body = mesh.primitives[0];
    const cgltf_primitive& hair = mesh.primitives[1];
    ASSERT_EQ(hair.attributes_count, body.attributes_count);
    for (std::size_t attribute = 0; attribute < body.attributes_count; ++attribute) {
        EXPECT_EQ(hair.attributes[attribute].data, body.attributes[attribute].data);
    }
    ASSERT_EQ(hair.targets_count, 2u);
    EXPECT_EQ(hair.targets[1].attributes[0].data, body.targets[1].attributes[0].data);
    ASSERT_EQ(hair.indices->count, 3u);
    EXPECT_EQ(cgltf_accessor_read_index(hair.indices, 0), 2u);
    EXPECT_EQ(cgltf_accessor_read_index(hair.indices, 2), 0u);
    EXPECT_EQ(cgltf_accessor_read_index(body.indices, 0), 0u);
    ASSERT_NE(hair.material, nullptr);
    EXPECT_EQ(std::string(hair.material->name), "probe_hair");
    EXPECT_EQ(hair.material->pbr_metallic_roughness.base_color_texture.texture->image, &parsed.data().images[1]);
}

TEST(CharacterGltfTest, ACutoutMaterialIsMaskedAtOneHalfAndDrawnFromBothSides) {
    const auto glb = writeCharacterGlb(characterWithAPart());
    ASSERT_TRUE(glb) << glb.error().m_message;
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    const cgltf_material& skin = *parsed.data().meshes[0].primitives[0].material;
    const cgltf_material& hair = *parsed.data().meshes[0].primitives[1].material;
    EXPECT_EQ(skin.alpha_mode, cgltf_alpha_mode_opaque);
    EXPECT_FALSE(skin.double_sided);
    EXPECT_EQ(hair.alpha_mode, cgltf_alpha_mode_mask);
    EXPECT_FLOAT_EQ(hair.alpha_cutoff, 0.5f);
    EXPECT_TRUE(hair.double_sided);
}

TEST(CharacterGltfTest, RefusesAPartWithoutWholeTrianglesInsideTheMesh) {
    CharacterAsset broken = characterWithAPart();
    broken.m_parts[0].m_indices = {0, 1};
    EXPECT_FALSE(writeCharacterGlb(broken));
    broken.m_parts[0].m_indices.clear();
    EXPECT_FALSE(writeCharacterGlb(broken));
    broken.m_parts[0].m_indices = {0, 1, 3};
    const auto glb = writeCharacterGlb(broken);
    ASSERT_FALSE(glb);
    EXPECT_EQ(glb.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

TEST(CharacterGltfTest, RefusesAPartMaterialWithAMissingImage) {
    CharacterAsset asset = characterWithAPart();
    asset.m_parts[0].m_material.m_baseColorImage = 2;
    EXPECT_FALSE(writeCharacterGlb(asset));
}

PngImage probeImage(const std::string& name) {
    return PngImage{name, {std::byte{0x89}, std::byte{'P'}, std::byte{'N'}, std::byte{'G'}}};
}

CharacterAsset characterShadedAsSkinHairAndCloth() {
    CharacterAsset asset = characterWithAPart();
    for (const char* name : {"skin", "flow", "weave", "shift"}) {
        asset.m_images.push_back(probeImage(name));
    }
    asset.m_material.m_normalImage = 0;
    asset.m_material.m_skin = SkinShading{
        .m_image = 2,
        .m_scattering = 0.8f,
        .m_curvature = 0.25f,
        .m_thickness = 0.9f,
        .m_transmission = {1, 0.4f, 0.2f}};
    asset.m_parts[0].m_material.m_strand = StrandShading{
        .m_flowImage = 3,
        .m_shiftImage = 5,
        .m_shiftScale = 0.35f,
        .m_specular = 0.6f,
        .m_primaryColour = {1, 1, 1},
        .m_secondaryColour = {0.5f, 0.4f, 0.3f}};
    CharacterPart cloth;
    cloth.m_indices = {0, 1, 2};
    cloth.m_material.m_name = "probe_cloth";
    cloth.m_material.m_baseColorImage = 0;
    cloth.m_material.m_normalImage = 0;
    cloth.m_material.m_detailNormal =
        DetailNormal{.m_image = 4, .m_tiling = 120.0f, .m_strength = 0.7f, .m_fadeStart = 0.4f, .m_fadeEnd = 1.5f};
    cloth.m_material.m_sheen = Sheen{.m_colour = {0.6f, 0.6f, 0.6f}, .m_colourImage = 0, .m_roughness = 0.45f};
    asset.m_parts.push_back(cloth);
    return asset;
}

nlohmann::json materialExtras(const cgltf_material& material) {
    return material.extras.data == nullptr ? nlohmann::json{} : nlohmann::json::parse(material.extras.data);
}

std::string imageOfTexture(const cgltf_data& data, std::size_t texture) {
    return texture < data.textures_count ? std::string(data.textures[texture].image->name) : std::string{};
}

TEST(CharacterGltfTest, SkinStrandAndDetailNormalSettingsAreJunkExtrasNamingTheirTextures) {
    const auto glb = writeCharacterGlb(characterShadedAsSkinHairAndCloth());
    ASSERT_TRUE(glb) << glb.error().m_message;
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    const cgltf_mesh& mesh = parsed.data().meshes[0];
    ASSERT_EQ(mesh.primitives_count, 3u);
    const nlohmann::json skin = materialExtras(*mesh.primitives[0].material)["junk.skin"];
    EXPECT_EQ(imageOfTexture(parsed.data(), skin["texture"].get<std::size_t>()), "skin");
    EXPECT_FLOAT_EQ(skin["scattering"].get<float>(), 0.8f);
    EXPECT_FLOAT_EQ(skin["curvature"].get<float>(), 0.25f);
    EXPECT_FLOAT_EQ(skin["thickness"].get<float>(), 0.9f);
    EXPECT_FLOAT_EQ(skin["transmission"][1].get<float>(), 0.4f);
    const nlohmann::json strand = materialExtras(*mesh.primitives[1].material)["junk.strand"];
    EXPECT_EQ(imageOfTexture(parsed.data(), strand["flowTexture"].get<std::size_t>()), "flow");
    EXPECT_EQ(imageOfTexture(parsed.data(), strand["shiftTexture"].get<std::size_t>()), "shift");
    EXPECT_FLOAT_EQ(strand["shiftScale"].get<float>(), 0.35f);
    EXPECT_FLOAT_EQ(strand["specular"].get<float>(), 0.6f);
    EXPECT_FLOAT_EQ(strand["secondaryColor"][2].get<float>(), 0.3f);
    const nlohmann::json cloth = materialExtras(*mesh.primitives[2].material);
    EXPECT_FALSE(cloth.contains("junk.skin"));
    const nlohmann::json& detail = cloth["junk.detailNormal"];
    EXPECT_EQ(imageOfTexture(parsed.data(), detail["texture"].get<std::size_t>()), "weave");
    EXPECT_FLOAT_EQ(detail["scale"].get<float>(), 120.0f);
    EXPECT_FLOAT_EQ(detail["strength"].get<float>(), 0.7f);
    EXPECT_FLOAT_EQ(detail["fadeStart"].get<float>(), 0.4f);
    EXPECT_FLOAT_EQ(detail["fadeEnd"].get<float>(), 1.5f);
}

TEST(CharacterGltfTest, SheenIsWrittenAsTheKhronosExtensionOnlyOnTheMaterialsThatHaveIt) {
    const auto glb = writeCharacterGlb(characterShadedAsSkinHairAndCloth());
    ASSERT_TRUE(glb) << glb.error().m_message;
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    const cgltf_mesh& mesh = parsed.data().meshes[0];
    EXPECT_FALSE(mesh.primitives[0].material->has_sheen);
    const cgltf_material& cloth = *mesh.primitives[2].material;
    ASSERT_TRUE(cloth.has_sheen);
    EXPECT_FLOAT_EQ(cloth.sheen.sheen_color_factor[0], 0.6f);
    EXPECT_FLOAT_EQ(cloth.sheen.sheen_roughness_factor, 0.45f);
    ASSERT_NE(cloth.sheen.sheen_color_texture.texture, nullptr);
    EXPECT_EQ(std::string(cloth.sheen.sheen_color_texture.texture->image->name), "albedo");
    ASSERT_EQ(parsed.data().extensions_used_count, 1u);
    EXPECT_EQ(std::string(parsed.data().extensions_used[0]), "KHR_materials_sheen");
}

TEST(CharacterGltfTest, RefusesSkinAndStrandShadingTogetherADetailWithoutANormalImageAndMissingImages) {
    CharacterAsset both = characterShadedAsSkinHairAndCloth();
    both.m_material.m_strand = StrandShading{};
    EXPECT_FALSE(writeCharacterGlb(both));
    CharacterAsset flat = characterShadedAsSkinHairAndCloth();
    flat.m_parts[1].m_material.m_normalImage.reset();
    EXPECT_FALSE(writeCharacterGlb(flat));
    for (std::size_t probe = 0; probe < 5; ++probe) {
        CharacterAsset missing = characterShadedAsSkinHairAndCloth();
        const std::uint32_t nowhere = static_cast<std::uint32_t>(missing.m_images.size());
        switch (probe) {
            case 0:
                missing.m_material.m_skin->m_image = nowhere;
                break;
            case 1:
                missing.m_parts[0].m_material.m_strand->m_flowImage = nowhere;
                break;
            case 2:
                missing.m_parts[0].m_material.m_strand->m_shiftImage = nowhere;
                break;
            case 3:
                missing.m_parts[1].m_material.m_detailNormal->m_image = nowhere;
                break;
            default:
                missing.m_parts[1].m_material.m_sheen->m_colourImage = nowhere;
                break;
        }
        EXPECT_FALSE(writeCharacterGlb(missing)) << probe;
    }
}

CharacterAsset characterWithTwoLooks() {
    CharacterAsset asset = characterWithAPart();
    asset.m_images.push_back(PngImage{"deep", {std::byte{0x89}, std::byte{'P'}, std::byte{'N'}, std::byte{'G'}}});
    MaterialVariant light{.m_name = "light", .m_material = asset.m_material};
    MaterialVariant deep{.m_name = "deep", .m_material = asset.m_material};
    deep.m_material.m_name = "probe_deep";
    deep.m_material.m_baseColorImage = 2;
    asset.m_materialVariants = {light, deep};
    return asset;
}

TEST(CharacterGltfTest, MaterialVariantsAreNamedAndMapOnlyTheFirstPrimitive) {
    const auto glb = writeCharacterGlb(characterWithTwoLooks());
    ASSERT_TRUE(glb) << glb.error().m_message;
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    ASSERT_EQ(parsed.data().variants_count, 2u);
    EXPECT_EQ(std::string(parsed.data().variants[0].name), "light");
    EXPECT_EQ(std::string(parsed.data().variants[1].name), "deep");
    const cgltf_mesh& mesh = parsed.data().meshes[0];
    EXPECT_EQ(mesh.primitives[1].mappings_count, 0u);
    const cgltf_primitive& body = mesh.primitives[0];
    ASSERT_EQ(body.mappings_count, 2u);
    EXPECT_EQ(body.mappings[1].variant, 1u);
    const cgltf_material& deep = *body.mappings[1].material;
    EXPECT_EQ(std::string(deep.name), "probe_deep");
    EXPECT_EQ(deep.pbr_metallic_roughness.base_color_texture.texture->image, &parsed.data().images[2]);
    EXPECT_EQ(body.mappings[0].variant, 0u);
    EXPECT_EQ(std::string(body.material->name), std::string(body.mappings[0].material->name));
}

TEST(CharacterGltfTest, RefusesAMaterialVariantWithoutANameOfItsOwnOrWithAMissingImage) {
    CharacterAsset asset = characterWithTwoLooks();
    asset.m_materialVariants[1].m_name = "light";
    EXPECT_FALSE(writeCharacterGlb(asset));
    asset.m_materialVariants[1].m_name.clear();
    EXPECT_FALSE(writeCharacterGlb(asset));
    asset.m_materialVariants[1].m_name = "deep";
    asset.m_materialVariants[1].m_material.m_baseColorImage = 3;
    const auto glb = writeCharacterGlb(asset);
    ASSERT_FALSE(glb);
    EXPECT_EQ(glb.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

CharacterAnimation nodAnimation() {
    CharacterAnimation animation;
    animation.m_name = "nod";
    const float half = std::sqrt(0.5f);
    animation.m_tracks.push_back(BoneTrack{
        .m_bone = 0,
        .m_rotationTimes = {0.0f, 1.0f},
        .m_rotations = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}},
        .m_translationTimes = {0.0f, 0.5f, 1.0f},
        .m_translations = {{0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.5f}, {0.0f, 1.0f, 1.0f}}});
    animation.m_tracks.push_back(BoneTrack{
        .m_bone = 2,
        .m_rotationTimes = {0.0f, 0.5f, 1.0f},
        .m_rotations = {{0.0f, 0.0f, 0.0f, 1.0f}, {half, 0.0f, 0.0f, half}, {0.0f, 0.0f, 0.0f, 1.0f}},
        .m_translationTimes = {},
        .m_translations = {}});
    animation.m_extras = nlohmann::json{{"licence", "CC BY 4.0"}};
    return animation;
}

TEST(CharacterGltfAnimationTest, WritesALinearChannelForEachTrack) {
    CharacterAsset asset = smallCharacter();
    asset.m_animations.push_back(nodAnimation());
    const auto glb = writeCharacterGlb(asset);
    ASSERT_TRUE(glb) << glb.error().m_message;
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    ASSERT_EQ(parsed.data().animations_count, 1u);
    const cgltf_animation& animation = parsed.data().animations[0];
    EXPECT_EQ(std::string(animation.name), "nod");
    ASSERT_EQ(animation.channels_count, 3u);
    EXPECT_EQ(animation.channels[0].target_node, parsed.node("root"));
    EXPECT_EQ(animation.channels[0].target_path, cgltf_animation_path_type_rotation);
    EXPECT_EQ(animation.channels[1].target_path, cgltf_animation_path_type_translation);
    EXPECT_EQ(animation.channels[2].target_node, parsed.node("head"));
    const cgltf_animation_sampler& nod = *animation.channels[2].sampler;
    EXPECT_EQ(nod.interpolation, cgltf_interpolation_type_linear);
    ASSERT_EQ(nod.input->count, 3u);
    EXPECT_TRUE(nod.input->has_max);
    EXPECT_FLOAT_EQ(nod.input->max[0], 1.0f);
    float key[4] = {};
    ASSERT_TRUE(cgltf_accessor_read_float(nod.output, 1, key, 4));
    EXPECT_NEAR(key[0], std::sqrt(0.5f), TOLERANCE);
    EXPECT_NEAR(key[3], std::sqrt(0.5f), TOLERANCE);
    const cgltf_animation_sampler& slide = *animation.channels[1].sampler;
    ASSERT_TRUE(cgltf_accessor_read_float(slide.output, 2, key, 3));
    EXPECT_FLOAT_EQ(key[2], 1.0f);
    ASSERT_NE(animation.extras.data, nullptr);
    EXPECT_EQ(nlohmann::json::parse(animation.extras.data)["licence"], "CC BY 4.0");
}

TEST(CharacterGltfAnimationTest, EachChannelHasItsOwnKeyTimes) {
    CharacterAsset asset = smallCharacter();
    asset.m_animations.push_back(nodAnimation());
    const auto glb = writeCharacterGlb(asset);
    ASSERT_TRUE(glb) << glb.error().m_message;
    const ParsedGlb parsed(glb.value());
    ASSERT_EQ(parsed.result(), cgltf_result_success);
    const cgltf_animation& animation = parsed.data().animations[0];
    const cgltf_accessor& still = *animation.channels[0].sampler->input;
    ASSERT_EQ(still.count, 2u);
    float time = 0.0f;
    ASSERT_TRUE(cgltf_accessor_read_float(&still, 1, &time, 1));
    EXPECT_FLOAT_EQ(time, 1.0f);
    EXPECT_FLOAT_EQ(still.max[0], 1.0f);
    EXPECT_EQ(animation.channels[1].sampler->input, animation.channels[2].sampler->input);
}

TEST(CharacterGltfAnimationTest, RefusesTimesThatDoNotIncreaseFromZero) {
    CharacterAsset asset = smallCharacter();
    asset.m_animations.push_back(nodAnimation());
    asset.m_animations[0].m_tracks[1].m_rotationTimes[2] = 0.5f;
    EXPECT_FALSE(writeCharacterGlb(asset));
    asset.m_animations[0] = nodAnimation();
    asset.m_animations[0].m_tracks[0].m_translationTimes[0] = 0.25f;
    EXPECT_FALSE(writeCharacterGlb(asset));
}

TEST(CharacterGltfAnimationTest, RefusesATrackWithoutAKeyPerTime) {
    CharacterAsset asset = smallCharacter();
    asset.m_animations.push_back(nodAnimation());
    asset.m_animations[0].m_tracks[0].m_translations.pop_back();
    EXPECT_FALSE(writeCharacterGlb(asset));
    asset.m_animations[0] = nodAnimation();
    asset.m_animations[0].m_tracks[1].m_bone = 3;
    EXPECT_FALSE(writeCharacterGlb(asset));
}

}  // namespace
}  // namespace MakersDozen::Tools::Gltf
