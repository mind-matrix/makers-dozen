#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "BlendDocument.h"
#include "MakersDozen/Export/BlendFile.h"
#include "TestCharacter.h"

namespace MakersDozen::Export {
namespace {

std::vector<std::byte> blank() {
    std::ifstream file(MD_TEST_BLEND_TEMPLATE, std::ios::binary);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(file), {}};
    const std::span<const std::byte> view = std::as_bytes(std::span(bytes));
    return {view.begin(), view.end()};
}

class BlendFileTest : public testing::Test {
protected:
    void SetUp() override {
        const std::vector<std::byte> file = blendFile(m_character, blank());
        ASSERT_FALSE(file.empty());
        m_document = BlendDocument::read(file);
        ASSERT_TRUE(m_document.has_value());
    }

    [[nodiscard]] BlendUnit& unit(std::string_view name) {
        BlendUnit* const found = m_document->find(name);
        EXPECT_NE(found, nullptr) << name;
        static BlendUnit none{{BlendBlock{}}};
        return found == nullptr ? none : *found;
    }

    /// The block of `owner` that the pointer `path` of `block` holds.
    [[nodiscard]] BlendBlock& follow(BlendUnit& owner, BlendBlock& block, std::string_view path) {
        const auto address = m_document->get<BlendAddress>(block, path);
        const auto found = std::ranges::find(owner.m_blocks, address, &BlendBlock::m_address);
        EXPECT_NE(found, owner.m_blocks.end()) << path;
        return found == owner.m_blocks.end() ? block : *found;
    }

    template <typename Number>
    [[nodiscard]] static std::vector<Number> numbers(const BlendBlock& block) {
        std::vector<Number> values(block.m_bytes.size() / sizeof(Number));
        std::memcpy(values.data(), block.m_bytes.data(), values.size() * sizeof(Number));
        return values;
    }

    Character m_character = Testing::flag();
    std::optional<BlendDocument> m_document;
};

TEST_F(BlendFileTest, HoldsTheMeshWithZUp) {
    BlendUnit& mesh = unit("MEBanner");
    BlendBlock& head = mesh.head();
    EXPECT_EQ(m_document->get<std::int32_t>(head, "totvert"), 4);
    EXPECT_EQ(m_document->get<std::int32_t>(head, "totpoly"), 2);
    EXPECT_EQ(m_document->get<std::int32_t>(head, "totloop"), 6);
    EXPECT_EQ(m_document->get<std::int32_t>(head, "totedge"), 5);
    BlendBlock& layers = follow(mesh, head, "vdata.layers");
    ASSERT_EQ(m_document->text(layers, "name", 0), "position");
    const std::vector<float> places = numbers<float>(follow(mesh, layers, "data"));
    EXPECT_EQ(std::vector<float>(places.begin() + 6, places.begin() + 9), (std::vector<float>{1.0f, 0.0f, 2.0f}));
}

TEST_F(BlendFileTest, EveryCornerKnowsTheEdgeToTheNext) {
    BlendUnit& mesh = unit("MEBanner");
    BlendBlock& corners = follow(mesh, mesh.head(), "ldata.layers");
    BlendBlock edge = corners;
    m_document->set(edge, "data", m_document->get<BlendAddress>(corners, "data", 1));
    const std::vector<std::int32_t> points = numbers<std::int32_t>(follow(mesh, corners, "data"));
    const std::vector<std::int32_t> edges = numbers<std::int32_t>(follow(mesh, edge, "data"));
    BlendBlock& sides = follow(mesh, mesh.head(), "edata.layers");
    const std::vector<std::int32_t> ends = numbers<std::int32_t>(follow(mesh, sides, "data"));
    ASSERT_EQ(points, (std::vector<std::int32_t>{0, 1, 2, 0, 2, 3}));
    for (std::size_t corner = 0; corner < points.size(); ++corner) {
        const std::int32_t next = points[corner % 3 == 2 ? corner - 2 : corner + 1];
        const auto side = static_cast<std::size_t>(edges[corner]);
        EXPECT_EQ(std::min(points[corner], next), ends[side * 2]);
        EXPECT_EQ(std::max(points[corner], next), ends[side * 2 + 1]);
    }
}

TEST_F(BlendFileTest, BonesHangOnEachOther) {
    BlendUnit& rig = unit("ARFlag");
    BlendBlock* const pole = m_document->findIn(rig, "Bone", "name", "pole");
    BlendBlock* const cloth = m_document->findIn(rig, "Bone", "name", "cloth");
    ASSERT_TRUE(pole != nullptr && cloth != nullptr);
    EXPECT_EQ(m_document->get<BlendAddress>(*cloth, "parent"), pole->m_address);
    EXPECT_EQ(m_document->get<BlendAddress>(*pole, "childbase.first"), cloth->m_address);
    EXPECT_FLOAT_EQ(m_document->get<float>(*cloth, "arm_head", 0, 2), 1.0f);
    EXPECT_FLOAT_EQ(m_document->get<float>(*cloth, "arm_tail", 0, 1), -0.5f);
    EXPECT_FLOAT_EQ(m_document->get<float>(*cloth, "length"), 0.5f);
}

TEST_F(BlendFileTest, OnlyBonesThatPeopleMoveAreShown) {
    BlendUnit& rig = unit("ARFlag");
    BlendBlock* const shown = m_document->findIn(rig, "BoneCollection", "name", "Bones");
    BlendBlock* const hidden = m_document->findIn(rig, "BoneCollection", "name", "Soft parts");
    ASSERT_TRUE(shown != nullptr && hidden != nullptr);
    const auto boneOf = [&](BlendBlock& collection) {
        BlendBlock& member = follow(rig, collection, "bones.first");
        return m_document->text(follow(rig, member, "bone"), "name");
    };
    EXPECT_EQ(boneOf(*shown), "pole");
    EXPECT_EQ(boneOf(*hidden), "cloth");
}

TEST_F(BlendFileTest, HasAnActionPerClip) {
    BlendUnit& bend = unit("ACBend");
    EXPECT_FLOAT_EQ(m_document->get<float>(bend.head(), "frame_end"), 30.0f);
    BlendBlock& curve = follow(bend, bend.head(), "curves.first");
    BlendBlock& path = follow(bend, curve, "rna_path");
    EXPECT_STREQ(reinterpret_cast<const char*>(path.m_bytes.data()), "pose.bones[\"cloth\"].location");
    EXPECT_EQ(m_document->get<std::int32_t>(curve, "totvert"), 2);
    EXPECT_NE(m_document->find("ACStand"), nullptr);
    EXPECT_EQ(m_document->find("ACClip"), nullptr);
}

TEST_F(BlendFileTest, OnlyPicturesThatThereAreFeedAMaterial) {
    BlendUnit& linen = unit("MALinen");
    std::vector<std::string> fed;
    for (BlendBlock& block : linen.m_blocks) {
        if (m_document->isA(block, "bNodeLink") &&
            m_document->text(follow(linen, block, "tonode"), "name") == "Surface") {
            fed.emplace_back(m_document->text(follow(linen, block, "tosock"), "identifier"));
        }
    }
    EXPECT_EQ(fed, std::vector<std::string>{"Base Color"});
}

TEST_F(BlendFileTest, PacksThePictures) {
    BlendUnit& picture = unit("IMflag_colours");
    EXPECT_EQ(m_document->text(picture.head(), "name"), "//flag_colours.png");
    const auto packed = std::ranges::find_if(
        picture.m_blocks, [&](const BlendBlock& block) { return m_document->isA(block, "PackedFile"); });
    ASSERT_NE(packed, picture.m_blocks.end());
    const std::vector<std::byte>& file = m_character.m_images[0].m_file;
    EXPECT_EQ(m_document->get<std::int32_t>(*packed, "size"), static_cast<std::int32_t>(file.size()));
    const std::vector<std::byte>& bytes = follow(picture, *packed, "data").m_bytes;
    EXPECT_TRUE(std::equal(file.begin(), file.end(), bytes.begin()));
}

TEST_F(BlendFileTest, HairFollowsLinesOfTheirOwnColourAndRadius) {
    BlendUnit& lines = unit("MEFlag hair lines");
    BlendBlock& head = lines.head();
    EXPECT_EQ(m_document->get<std::int32_t>(head, "totvert"), 5);
    BlendBlock& sides = follow(lines, head, "edata.layers");
    EXPECT_EQ(numbers<std::int32_t>(follow(lines, sides, "data")), (std::vector<std::int32_t>{0, 1, 2, 3, 3, 4}));
    BlendBlock& layers = follow(lines, head, "vdata.layers");
    const auto layer = [&](std::string_view name) -> BlendBlock& {
        BlendBlock found = layers;
        for (std::size_t at = 0; at < layers.m_count; ++at) {
            if (m_document->text(layers, "name", at) == name) {
                m_document->set(found, "data", m_document->get<BlendAddress>(layers, "data", at));
            }
        }
        return follow(lines, found, "data");
    };
    EXPECT_EQ(numbers<float>(layer("radius")), m_character.m_strands.m_radii);
    EXPECT_EQ(numbers<std::uint8_t>(layer("colour"))[4], 11);
    EXPECT_EQ(m_document->get<BlendAddress>(unit("OBFlag hair lines").head(), "data"), lines.head().m_address);
    EXPECT_NE(m_document->find("OBFlag hair"), nullptr);
}

TEST_F(BlendFileTest, OneLevelIsInTheCollectionOfTheCharacter) {
    BlendUnit& collection = unit("GRFlag");
    const auto objects = std::ranges::count_if(
        collection.m_blocks, [&](const BlendBlock& block) { return m_document->isA(block, "CollectionObject"); });
    EXPECT_EQ(objects, 4);
    EXPECT_EQ(m_document->get<BlendAddress>(collection.head(), "children.first"), 0u);
}

TEST(BlendLevelsTest, EveryLevelHasACollectionAndOnlyTheFirstIsInTheView) {
    Character character = Testing::flag();
    character.m_strands = {};
    character.m_levels.resize(3, character.m_levels.front());
    std::optional<BlendDocument> document = BlendDocument::read(blendFile(character, blank()));
    ASSERT_TRUE(document.has_value());
    EXPECT_EQ(document->find("OBHair"), nullptr);
    EXPECT_EQ(document->find("OBHair lines"), nullptr);
    BlendUnit* const scene = document->find("SCScene");
    ASSERT_NE(scene, nullptr);
    constexpr std::int16_t LEFT_OUT = 1 << 4;
    for (std::size_t level = 0; level < 3; ++level) {
        const std::string name = std::to_string(level);
        BlendUnit* const collection = document->find("GRFlag_LOD" + name);
        ASSERT_NE(collection, nullptr);
        EXPECT_NE(document->find("OBBanner_LOD" + name), nullptr);
        const auto view = std::ranges::find_if(scene->m_blocks, [&](BlendBlock& block) {
            return document->isA(block, "LayerCollection") &&
                   document->get<BlendAddress>(block, "collection") == collection->head().m_address;
        });
        ASSERT_NE(view, scene->m_blocks.end());
        EXPECT_EQ((document->get<std::int16_t>(*view, "flag") & LEFT_OUT) != 0, level > 0);
    }
}

TEST_F(BlendFileTest, NamesWhoMadeWhat) {
    BlendUnit& credits = unit("TXCredits");
    BlendBlock& line = follow(credits, credits.head(), "lines.first");
    EXPECT_STREQ(reinterpret_cast<const char*>(follow(credits, line, "line").m_bytes.data()), "Made by a test.");
}

TEST_F(BlendFileTest, CarriesItsLicencesAfterTheCredits) {
    BlendUnit& credits = unit("TXCredits");
    BlendBlock* line = &follow(credits, credits.head(), "lines.first");
    std::string text;
    while (true) {
        text += reinterpret_cast<const char*>(follow(credits, *line, "line").m_bytes.data());
        if (m_document->get<BlendAddress>(*line, "next") == 0) {
            break;
        }
        text += '\n';
        line = &follow(credits, *line, "next");
    }
    EXPECT_EQ(text, "Made by a test.\nSecond line.\n\nFree for all.\nNo warranty.");
}

TEST(BlendFileRefusalTest, WritesNothingWithoutItsTemplate) {
    std::vector<std::byte> file = blank();
    EXPECT_TRUE(blendFile(Testing::flag(), {}).empty());
    file.resize(file.size() / 2);
    EXPECT_TRUE(blendFile(Testing::flag(), file).empty());
}

TEST(BlendFileRefusalTest, WritesNothingForABrokenCharacter) {
    Character character = Testing::flag();
    character.m_clips[0].m_tracks[0].m_joint = 7;
    EXPECT_TRUE(blendFile(character, blank()).empty());
}

}  // namespace
}  // namespace MakersDozen::Export
