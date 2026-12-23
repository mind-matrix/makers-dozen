#include <gtest/gtest.h>

#include <string>

#include "MakersDozen/Tools/Surface/Garment.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr const char* PROXY = R"(# a garment
name Test Shirt
author Someone
license CC0
obj_file shirt.obj
material shirt.mhmat
x_scale 10 20 2.5
verts 0
7
1 2 3 0.5 0.25 0.25 0.1 -0.2 0.3
4 5 6 1.0 0.0 0.0 0 0 0
9
delete_verts
11 14 - 16
30
)";

constexpr const char* QUAD_OBJ = R"(v 0 0 0
v 1 0 0
v 1 1 0
v 0 1 0
vt 0 0
vt 1 0
vt 1 1
vt 0 1
f 1/1 2/2 3/3 -1/-1
)";

TEST(GarmentTest, ParsesBindingsScalesHiddenVerticesAndTheHeader) {
    const auto garment = parseGarment("shirt", PROXY, QUAD_OBJ);
    ASSERT_TRUE(garment) << garment.error().m_message;
    const Garment& parsed = garment.value();
    EXPECT_EQ(parsed.m_id, "shirt");
    EXPECT_EQ(parsed.m_name, "Test Shirt");
    EXPECT_EQ(parsed.m_author, "Someone");
    EXPECT_EQ(parsed.m_licence, "CC0");
    ASSERT_EQ(parsed.m_bindings.size(), 4u);
    EXPECT_EQ(parsed.m_bindings[0].m_baseVertices, (std::array<std::uint32_t, 3>{7, 7, 7}));
    EXPECT_EQ(parsed.m_bindings[0].m_weights, (std::array<double, 3>{1.0, 0.0, 0.0}));
    EXPECT_EQ(parsed.m_bindings[1].m_baseVertices, (std::array<std::uint32_t, 3>{1, 2, 3}));
    EXPECT_EQ(parsed.m_bindings[1].m_weights, (std::array<double, 3>{0.5, 0.25, 0.25}));
    EXPECT_DOUBLE_EQ(parsed.m_bindings[1].m_offset.y, -0.2);
    EXPECT_DOUBLE_EQ(parsed.m_bindings[1].m_offset.z, 0.3);
    ASSERT_TRUE(parsed.m_scales[0].has_value());
    EXPECT_EQ(parsed.m_scales[0]->m_first, 10u);
    EXPECT_EQ(parsed.m_scales[0]->m_second, 20u);
    EXPECT_DOUBLE_EQ(parsed.m_scales[0]->m_distance, 2.5);
    EXPECT_FALSE(parsed.m_scales[1].has_value());
    EXPECT_EQ(parsed.m_hiddenBaseVertices, (std::vector<std::uint32_t>{11, 14, 15, 16, 30}));
}

TEST(GarmentTest, ReadsTheSwayStiffnessFromTheHeader) {
    const std::string proxy = std::string("sway 0.3\n") + PROXY;
    const auto swaying = parseGarment("shirt", proxy, QUAD_OBJ);
    ASSERT_TRUE(swaying) << swaying.error().m_message;
    ASSERT_TRUE(swaying.value().m_swayStiffness.has_value());
    EXPECT_FLOAT_EQ(*swaying.value().m_swayStiffness, 0.3f);
    const auto still = parseGarment("shirt", PROXY, QUAD_OBJ);
    ASSERT_TRUE(still) << still.error().m_message;
    EXPECT_FALSE(still.value().m_swayStiffness.has_value());
}

TEST(GarmentTest, RefusesASwayStiffnessOutsideTheUnitRange) {
    for (const char* line : {"sway 1.5\n", "sway -0.1\n", "sway\n", "sway 0.2 0.3\n"}) {
        const auto garment = parseGarment("shirt", std::string(line) + PROXY, QUAD_OBJ);
        ASSERT_FALSE(garment) << line;
        EXPECT_NE(garment.error().m_message.find("sway needs one number in [0, 1]"), std::string::npos);
    }
}

TEST(GarmentTest, ReadsTheSwayDampingGuidesAndMessinessFromTheHeader) {
    const auto hair = parseGarment("hair", std::string("damping 0.25\nguides 24\nmessiness 0.4\n") + PROXY, QUAD_OBJ);
    ASSERT_TRUE(hair) << hair.error().m_message;
    ASSERT_TRUE(hair.value().m_swayDamping.has_value());
    EXPECT_FLOAT_EQ(*hair.value().m_swayDamping, 0.25f);
    ASSERT_TRUE(hair.value().m_swayGuides.has_value());
    EXPECT_EQ(*hair.value().m_swayGuides, 24U);
    ASSERT_TRUE(hair.value().m_messiness.has_value());
    EXPECT_FLOAT_EQ(*hair.value().m_messiness, 0.4f);
    const auto plain = parseGarment("hair", PROXY, QUAD_OBJ);
    ASSERT_TRUE(plain);
    EXPECT_FALSE(plain.value().m_swayDamping.has_value());
    EXPECT_FALSE(plain.value().m_swayGuides.has_value());
    EXPECT_FALSE(plain.value().m_messiness.has_value());
}

TEST(GarmentTest, RefusesADampingOrMessinessOutsideTheUnitRange) {
    for (const char* line :
         {"damping 1.5\n", "damping -0.1\n", "damping\n", "messiness 1.01\n", "messiness -0.5\n", "messiness 0 1\n"}) {
        const auto garment = parseGarment("hair", std::string(line) + PROXY, QUAD_OBJ);
        ASSERT_FALSE(garment) << line;
        const std::string key = std::string(line).substr(0, std::string(line).find_first_of(" \n"));
        EXPECT_NE(garment.error().m_message.find(key + " needs one number in [0, 1]"), std::string::npos) << line;
    }
    EXPECT_TRUE(parseGarment("hair", std::string("damping 1\nmessiness 0\n") + PROXY, QUAD_OBJ));
}

TEST(GarmentTest, ReadsTheSwayGravityAndDragFromTheHeader) {
    const auto hair = parseGarment("hair", std::string("gravity 0.35\ndrag 20\n") + PROXY, QUAD_OBJ);
    ASSERT_TRUE(hair) << hair.error().m_message;
    ASSERT_TRUE(hair.value().m_swayGravity.has_value());
    EXPECT_FLOAT_EQ(*hair.value().m_swayGravity, 0.35f);
    ASSERT_TRUE(hair.value().m_swayDrag.has_value());
    EXPECT_FLOAT_EQ(*hair.value().m_swayDrag, 20.0f);
    EXPECT_FALSE(hair.value().m_swayDamping.has_value());
    EXPECT_FALSE(hair.value().m_messiness.has_value());
    const auto plain = parseGarment("hair", PROXY, QUAD_OBJ);
    ASSERT_TRUE(plain);
    EXPECT_FALSE(plain.value().m_swayGravity.has_value());
    EXPECT_FALSE(plain.value().m_swayDrag.has_value());
    for (const char* line : {"gravity 1.2\n", "gravity -0.1\n", "gravity\n"}) {
        const auto refused = parseGarment("hair", std::string(line) + PROXY, QUAD_OBJ);
        ASSERT_FALSE(refused) << line;
        EXPECT_NE(refused.error().m_message.find("gravity needs one number in [0, 1]"), std::string::npos) << line;
    }
    for (const char* line : {"drag 31\n", "drag -1\n", "drag\n", "drag 2 3\n"}) {
        const auto refused = parseGarment("hair", std::string(line) + PROXY, QUAD_OBJ);
        ASSERT_FALSE(refused) << line;
        EXPECT_NE(refused.error().m_message.find("drag needs one number in [0, 30]"), std::string::npos) << line;
    }
    const auto edges = parseGarment("hair", std::string("gravity 1\ndrag 30\n") + PROXY, QUAD_OBJ);
    ASSERT_TRUE(edges);
    EXPECT_FLOAT_EQ(*edges.value().m_swayDrag, 30.0f);
    EXPECT_TRUE(parseGarment("hair", std::string("drag 0\ngravity 0\n") + PROXY, QUAD_OBJ));
}

TEST(GarmentTest, RefusesAGuideCountThatIsNotAWholeNumberFromOneToThirtyTwo) {
    for (const char* line : {"guides 0\n", "guides 33\n", "guides 4.5\n", "guides -2\n", "guides\n", "guides 4 5\n"}) {
        const auto garment = parseGarment("hair", std::string(line) + PROXY, QUAD_OBJ);
        ASSERT_FALSE(garment) << line;
        EXPECT_NE(garment.error().m_message.find("guides needs one whole number from 1 to 32"), std::string::npos);
    }
    const auto most = parseGarment("hair", std::string("guides 32\n") + PROXY, QUAD_OBJ);
    ASSERT_TRUE(most);
    EXPECT_EQ(*most.value().m_swayGuides, 32U);
    EXPECT_TRUE(parseGarment("hair", std::string("guides 1\n") + PROXY, QUAD_OBJ));
}

TEST(GarmentTest, ReadsTheStrandLengthFromTheHeader) {
    const auto stranded = parseGarment("hair", std::string("strands 0.08\n") + PROXY, QUAD_OBJ);
    ASSERT_TRUE(stranded) << stranded.error().m_message;
    ASSERT_TRUE(stranded.value().m_strandLength.has_value());
    EXPECT_FLOAT_EQ(*stranded.value().m_strandLength, 0.08f);
    const auto longest = parseGarment("hair", std::string("strands 0.5\n") + PROXY, QUAD_OBJ);
    ASSERT_TRUE(longest) << longest.error().m_message;
    const auto bare = parseGarment("hair", PROXY, QUAD_OBJ);
    ASSERT_TRUE(bare) << bare.error().m_message;
    EXPECT_FALSE(bare.value().m_strandLength.has_value());
}

TEST(GarmentTest, RefusesAStrandLengthThatIsNotPositiveOrTooLong) {
    for (const char* line : {"strands 0\n", "strands 0.51\n", "strands\n", "strands 0.1 0.2\n"}) {
        const auto garment = parseGarment("hair", std::string(line) + PROXY, QUAD_OBJ);
        ASSERT_FALSE(garment) << line;
        EXPECT_NE(garment.error().m_message.find("strands needs one length"), std::string::npos);
    }
}

TEST(GarmentTest, TriangulatesFacesAsFansAndFlipsTextureRows) {
    const auto garment = parseGarment("shirt", PROXY, QUAD_OBJ);
    ASSERT_TRUE(garment);
    EXPECT_EQ(garment.value().m_triangles, (std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3}));
    EXPECT_EQ(garment.value().m_triangleUvs, (std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3}));
    ASSERT_EQ(garment.value().m_uvs.size(), 4u);
    EXPECT_FLOAT_EQ(garment.value().m_uvs[0][1], 1.0f);
    EXPECT_FLOAT_EQ(garment.value().m_uvs[2][1], 0.0f);
}

TEST(GarmentTest, KeepsTheMeshsVertexPositions) {
    const auto garment = parseGarment("shirt", PROXY, QUAD_OBJ);
    ASSERT_TRUE(garment);
    ASSERT_EQ(garment.value().m_positions.size(), 4u);
    EXPECT_EQ(garment.value().m_positions[2], (std::array<float, 3>{1.0f, 1.0f, 0.0f}));
    const auto malformed = parseGarment("shirt", PROXY, std::string("v 1 2\n") + QUAD_OBJ);
    ASSERT_FALSE(malformed);
    EXPECT_NE(malformed.error().m_message.find("a vertex needs three numbers"), std::string::npos);
}

TEST(GarmentTest, ReadsWhetherTheGarmentIsRigid) {
    const auto rigid = parseGarment("shoes", std::string("rigid\n") + PROXY, QUAD_OBJ);
    ASSERT_TRUE(rigid) << rigid.error().m_message;
    EXPECT_TRUE(rigid.value().m_rigid);
    const auto soft = parseGarment("shoes", PROXY, QUAD_OBJ);
    ASSERT_TRUE(soft);
    EXPECT_FALSE(soft.value().m_rigid);
    const auto valued = parseGarment("shoes", std::string("rigid yes\n") + PROXY, QUAD_OBJ);
    ASSERT_FALSE(valued);
    EXPECT_NE(valued.error().m_message.find("rigid takes no value"), std::string::npos);
}

TEST(GarmentTest, RefusesAGarmentWithoutALicence) {
    std::string proxy = PROXY;
    proxy.replace(proxy.find("license CC0"), std::string("license CC0").size(), "comment no terms");
    const auto garment = parseGarment("shirt", proxy, QUAD_OBJ);
    ASSERT_FALSE(garment);
    EXPECT_EQ(garment.error().m_code, Common::ToolErrorCode::INVALID_DATA);
    EXPECT_NE(garment.error().m_message.find("license"), std::string::npos);
}

TEST(GarmentTest, RefusesAMeshWhoseVertexCountDisagreesWithTheBindings) {
    const auto garment = parseGarment("shirt", PROXY, "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nf 1/1 2/1 3/1\n");
    ASSERT_FALSE(garment);
    EXPECT_NE(garment.error().m_message.find("binds 4 vertices but its mesh has 3"), std::string::npos);
}

TEST(GarmentTest, NamesTheLineOfAMalformedBinding) {
    std::string proxy = PROXY;
    proxy.replace(proxy.find("4 5 6 1.0"), std::string("4 5 6 1.0").size(), "4 5 6 one");
    const auto garment = parseGarment("shirt", proxy, QUAD_OBJ);
    ASSERT_FALSE(garment);
    EXPECT_NE(garment.error().m_message.find("mhclo line 11"), std::string::npos);
}

TEST(GarmentTest, RefusesAFaceCornerOutsideTheMesh) {
    std::string obj = QUAD_OBJ;
    obj.replace(obj.find("f 1/1"), std::string("f 1/1").size(), "f 5/1");
    const auto garment = parseGarment("shirt", PROXY, obj);
    ASSERT_FALSE(garment);
    EXPECT_NE(garment.error().m_message.find("obj line 9"), std::string::npos);
}

TEST(GarmentTest, ParsesTheMaterialColourAndTexture) {
    const auto material =
        parseGarmentMaterial("name x\ndiffuseColor 0.25 0.5 0.75\ndiffuseTexture textures/shirt.png\n");
    ASSERT_TRUE(material) << material.error().m_message;
    EXPECT_EQ(material.value().m_colour, (Colour{0.25f, 0.5f, 0.75f, 1.0f}));
    EXPECT_EQ(material.value().m_texture, "textures/shirt.png");
    EXPECT_FALSE(material.value().m_cutout);
    EXPECT_FALSE(parseGarmentMaterial("diffuseColor 0.25 0.5\n"));
}

TEST(GarmentTest, ParsesTheNormalAndOcclusionMapsAndTheRoughness) {
    const auto material = parseGarmentMaterial(
        "diffuseTexture shirt.png\nnormalmapTexture maps/shirt normal.png\naomapTexture shirt_ao.png\nroughness 0.4\n");
    ASSERT_TRUE(material) << material.error().m_message;
    EXPECT_EQ(material.value().m_normalMap, "maps/shirt normal.png");
    EXPECT_EQ(material.value().m_occlusionMap, "shirt_ao.png");
    EXPECT_EQ(material.value().m_roughness, std::optional<float>(0.4f));
    const auto plain = parseGarmentMaterial("diffuseTexture shirt.png\n");
    ASSERT_TRUE(plain) << plain.error().m_message;
    EXPECT_FALSE(plain.value().m_normalMap);
    EXPECT_FALSE(plain.value().m_occlusionMap);
    EXPECT_FALSE(plain.value().m_roughness);
}

TEST(GarmentTest, RefusesARoughnessOutsideTheUnitRange) {
    EXPECT_TRUE(parseGarmentMaterial("roughness 0\n"));
    EXPECT_TRUE(parseGarmentMaterial("roughness 1\n"));
    const auto high = parseGarmentMaterial("name x\nroughness 1.5\n");
    ASSERT_FALSE(high);
    EXPECT_NE(high.error().m_message.find("mhmat line 2"), std::string::npos);
    EXPECT_FALSE(parseGarmentMaterial("roughness -0.1\n"));
    EXPECT_FALSE(parseGarmentMaterial("roughness\n"));
    EXPECT_FALSE(parseGarmentMaterial("roughness 0.5 0.5\n"));
}

TEST(GarmentTest, ATransparentMaterialCutsTheGarmentOut) {
    const auto cutout = parseGarmentMaterial("diffuseTexture hair.png\ntransparent True\n");
    ASSERT_TRUE(cutout) << cutout.error().m_message;
    EXPECT_TRUE(cutout.value().m_cutout);
    const auto solid = parseGarmentMaterial("transparent False\n");
    ASSERT_TRUE(solid) << solid.error().m_message;
    EXPECT_FALSE(solid.value().m_cutout);
    const auto wrong = parseGarmentMaterial("name hair\ntransparent yes\n");
    ASSERT_FALSE(wrong);
    EXPECT_NE(wrong.error().m_message.find("mhmat line 2"), std::string::npos);
}

TEST(GarmentTest, ProxyFilesNamesTheMeshAndMaterial) {
    const ProxyFiles files = proxyFiles(PROXY);
    EXPECT_EQ(files.m_obj, "shirt.obj");
    EXPECT_EQ(files.m_material, "shirt.mhmat");
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
