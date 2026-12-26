#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "MakersDozen/Export/GltfFile.h"
#include "TestCharacter.h"

namespace MakersDozen::Export {
namespace {

using Json = nlohmann::json;

/// The JSON that the .glb file `file` starts with.
[[nodiscard]] Json jsonOf(const std::vector<std::byte>& file) {
    std::uint32_t length = 0;
    std::memcpy(&length, file.data() + 12, sizeof length);
    const auto* const text = reinterpret_cast<const char*>(file.data() + 20);
    return Json::parse(text, text + length, nullptr, false);
}

/// A .glb file taken apart: its JSON and its buffer.
class GltfFileTest : public testing::Test {
protected:
    void SetUp() override {
        m_file = gltfFile(m_character);
        ASSERT_GE(m_file.size(), 20u);
        EXPECT_EQ(std::memcmp(m_file.data(), "glTF", 4), 0);
        EXPECT_EQ(word(4), 2u);
        EXPECT_EQ(word(8), m_file.size());
        const std::uint32_t length = word(12);
        EXPECT_EQ(length % 4, 0u);
        m_json = jsonOf(m_file);
        ASSERT_FALSE(m_json.is_discarded());
        m_buffer = 20 + length + 8;
        const auto bytes = m_json["buffers"][0]["byteLength"].get<std::uint32_t>();
        EXPECT_EQ(word(20 + length), (bytes + 3) / 4 * 4);
    }

    [[nodiscard]] std::uint32_t word(std::size_t at) const {
        std::uint32_t value = 0;
        std::memcpy(&value, m_file.data() + at, sizeof value);
        return value;
    }

    /// The numbers of the accessor `index`, which holds floats.
    [[nodiscard]] std::vector<float> floats(const Json& index) const {
        const Json& accessor = m_json["accessors"][index.get<std::size_t>()];
        EXPECT_EQ(accessor["componentType"], 5126);
        const std::size_t width = accessor["type"] == "SCALAR" ? 1
                                  : accessor["type"] == "MAT4"
                                      ? 16
                                      : static_cast<std::size_t>(accessor["type"].get<std::string>()[3] - '0');
        std::vector<float> numbers(accessor["count"].get<std::size_t>() * width);
        std::memcpy(numbers.data(), m_file.data() + start(accessor), numbers.size() * sizeof(float));
        return numbers;
    }

    [[nodiscard]] std::size_t start(const Json& accessor) const {
        const Json& view = m_json["bufferViews"][accessor["bufferView"].get<std::size_t>()];
        return m_buffer + view["byteOffset"].get<std::size_t>() + accessor.value("byteOffset", std::size_t{0});
    }

    Character m_character = Testing::flag();
    std::vector<std::byte> m_file;
    Json m_json;
    std::size_t m_buffer = 0;
};

TEST_F(GltfFileTest, HoldsTheMeshWithItsBounds) {
    const Json& primitive = m_json["meshes"][0]["primitives"][0];
    const Json& position = m_json["accessors"][primitive["attributes"]["POSITION"].get<std::size_t>()];
    EXPECT_EQ(position["min"], Json({0.0, 1.0, 0.0}));
    EXPECT_EQ(position["max"], Json({1.0, 2.0, 0.0}));
    EXPECT_EQ(m_json["accessors"][primitive["indices"].get<std::size_t>()]["count"], 6);
    EXPECT_FALSE(primitive["attributes"].contains("JOINTS_1"));
    EXPECT_EQ(floats(primitive["attributes"]["NORMAL"])[2], 1.0f);
}

TEST_F(GltfFileTest, SharesOfJointsAddUpToOne) {
    const Json& attributes = m_json["meshes"][0]["primitives"][0]["attributes"];
    const Json& weights = m_json["accessors"][attributes["WEIGHTS_0"].get<std::size_t>()];
    ASSERT_EQ(weights["componentType"], 5123);
    std::array<std::uint16_t, 4> first{};
    std::memcpy(first.data(), m_file.data() + start(weights), sizeof first);
    EXPECT_NEAR(first[0], 0.75 * 65535, 1.0);
    EXPECT_EQ(first[0] + first[1] + first[2] + first[3], 65535);
}

TEST_F(GltfFileTest, JointsHangOnEachOtherAndRestWhereTheyWere) {
    const Json& skin = m_json["skins"][0];
    EXPECT_EQ(skin["joints"], Json({0, 1}));
    EXPECT_EQ(m_json["nodes"][0]["children"], Json({1}));
    EXPECT_EQ(m_json["nodes"][1]["translation"], Json({0.0, 1.0, 0.0}));
    const std::vector<float> inverse = floats(skin["inverseBindMatrices"]);
    ASSERT_EQ(inverse.size(), 32u);
    EXPECT_EQ(inverse[16 + 13], -1.0f);
}

TEST_F(GltfFileTest, ClipsAreCubicsWithTheirSpeed) {
    const Json& bend = m_json["animations"][0];
    EXPECT_EQ(bend["name"], "Bend");
    EXPECT_EQ(bend["extras"]["metresPerSecond"], 1.5);
    EXPECT_EQ(bend["extras"]["loops"], false);
    ASSERT_EQ(bend["channels"].size(), 3u);
    const Json& turn = bend["channels"][1];
    EXPECT_EQ(turn["target"]["path"], "rotation");
    const Json& sampler = bend["samplers"][turn["sampler"].get<std::size_t>()];
    EXPECT_EQ(sampler["interpolation"], "CUBICSPLINE");
    EXPECT_EQ(floats(sampler["input"]), (std::vector<float>{0.0f, 1.0f}));
    const std::vector<float> values = floats(sampler["output"]);
    ASSERT_EQ(values.size(), 24u);
    EXPECT_FLOAT_EQ(values[16], 0.70710678f);
    const Json& still = m_json["animations"][1];
    EXPECT_EQ(still["samplers"][1]["interpolation"], "STEP");
}

TEST_F(GltfFileTest, MaterialsHoldTheirPicturesAndValues) {
    const Json& linen = m_json["materials"][0];
    EXPECT_EQ(linen["pbrMetallicRoughness"]["baseColorTexture"]["index"], 0);
    EXPECT_NEAR(linen["extensions"]["KHR_materials_sheen"]["sheenColorFactor"][0].get<double>(), 0.25, 1.0e-6);
    EXPECT_NEAR(m_json["materials"][1]["pbrMetallicRoughness"]["baseColorFactor"][2].get<double>(), 0.3, 1.0e-6);
    const Json& image = m_json["images"][0];
    EXPECT_EQ(image["mimeType"], "image/png");
    const Json& view = m_json["bufferViews"][image["bufferView"].get<std::size_t>()];
    ASSERT_EQ(view["byteLength"], m_character.m_images[0].m_file.size());
    EXPECT_EQ(
        std::memcmp(
            m_file.data() + m_buffer + view["byteOffset"].get<std::size_t>(),
            m_character.m_images[0].m_file.data(),
            m_character.m_images[0].m_file.size()),
        0);
    EXPECT_EQ(m_json["asset"]["copyright"], m_character.m_credits);
}

TEST(GltfMaterialTest, MetalAndGlassAreSaidToBeThat) {
    Character character = Testing::flag();
    character.m_materials[0] = {.m_name = "Gold", .m_kind = Material::Kind::ACCESSORY, .m_metalness = 1.0f};
    character.m_materials[1] = {.m_name = "Lens", .m_kind = Material::Kind::GLASS, .m_isSeeThrough = true};

    const Json materials = jsonOf(gltfFile(character))["materials"];

    EXPECT_EQ(materials[0]["pbrMetallicRoughness"]["metallicFactor"], 1.0);
    EXPECT_FALSE(materials[0].contains("alphaMode"));
    EXPECT_EQ(materials[1]["pbrMetallicRoughness"]["metallicFactor"], 0.0);
    EXPECT_EQ(materials[1]["alphaMode"], "BLEND");
}

TEST(GltfLevelsTest, OnlyTheMostDetailedLevelIsInTheSceneAndItNamesTheOthers) {
    Character character = Testing::flag();
    character.m_levels.push_back(character.m_levels.front());
    character.m_levels.push_back(character.m_levels.front());
    const Json json = jsonOf(gltfFile(character));
    const Json& nodes = json["nodes"];
    ASSERT_EQ(json["scenes"][0]["nodes"].size(), 2u);
    const Json& first = nodes[json["scenes"][0]["nodes"][1].get<std::size_t>()];
    EXPECT_EQ(first["name"], "Flag_LOD0");
    EXPECT_EQ(nodes[first["children"][0].get<std::size_t>()]["name"], "Banner_LOD0");
    const Json& others = first["extensions"]["MSFT_lod"]["ids"];
    ASSERT_EQ(others.size(), 2u);
    for (std::size_t level = 1; level < 3; ++level) {
        const Json& other = nodes[others[level - 1].get<std::size_t>()];
        EXPECT_EQ(other["name"], "Flag_LOD" + std::to_string(level));
        const Json& banner = nodes[other["children"][0].get<std::size_t>()];
        EXPECT_EQ(json["meshes"][banner["mesh"].get<std::size_t>()]["name"], "Banner_LOD" + std::to_string(level));
        EXPECT_EQ(json["skins"][banner["skin"].get<std::size_t>()]["joints"], json["skins"][0]["joints"]);
    }
    const Json& coverage = first["extras"]["MSFT_screencoverage"];
    ASSERT_EQ(coverage.size(), 3u);
    EXPECT_GT(coverage[0].get<float>(), coverage[1].get<float>());
    EXPECT_GT(coverage[1].get<float>(), coverage[2].get<float>());
    const Json& used = json["extensionsUsed"];
    EXPECT_NE(std::ranges::find(used, "MSFT_lod"), used.end());
}

TEST_F(GltfFileTest, SaysNothingOfLevelsWhenThereIsOne) {
    EXPECT_EQ(m_json.dump().find("LOD"), std::string::npos);
    EXPECT_EQ(m_json.dump().find("MSFT"), std::string::npos);
}

TEST_F(GltfFileTest, CarriesItsLicences) {
    EXPECT_EQ(m_json["asset"]["extras"]["licences"], m_character.m_licences);
}

TEST(GltfFileRefusalTest, WritesNothingForABrokenCharacter) {
    Character character = Testing::flag();
    character.m_levels[0].m_meshes[0].m_material = 9;
    EXPECT_TRUE(gltfFile(character).empty());
}

}  // namespace
}  // namespace MakersDozen::Export
