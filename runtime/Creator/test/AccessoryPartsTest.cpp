#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/AccessoryParts.h"

namespace MakersDozen::Creator {
namespace {

class AccessoryPartsTest : public ::testing::Test {
protected:
    [[nodiscard]] std::vector<FittedAccessory> fit(const WornAccessory& worn) {
        const std::unique_ptr<ArrayFile> file =
            ArrayFile::create(Testing::readData("accessories/" + std::string(accessoryFile(worn.m_kind)) + ".mdca"));
        m_accessories.push_back(
            Accessory::create(*file, Testing::bodySpace().surface().surfaceSize(), m_body.m_joints.size()));
        return m_accessories.back()->fit(worn, m_body, {});
    }

    /// The texel of `image` that `mesh` shows at the first corner of its triangle `triangle`.
    [[nodiscard]] static std::array<int, 4>
    texel(const ColourImage& image, const Export::Mesh& mesh, std::size_t triangle) {
        const Junk::Core::Vec2 uv = mesh.m_vertices[mesh.m_triangles[triangle * 3]].m_uv;
        const auto x = static_cast<std::size_t>(uv.x * static_cast<float>(image.m_width));
        const auto y = static_cast<std::size_t>(uv.y * static_cast<float>(image.m_height));
        const std::size_t at = (y * image.m_width + x) * 4;
        return {image.m_texels[at], image.m_texels[at + 1], image.m_texels[at + 2], image.m_texels[at + 3]};
    }

    BodyShape m_body = Testing::bodySpace().shape({});
    std::vector<std::unique_ptr<Accessory>> m_accessories;
};

TEST_F(AccessoryPartsTest, KeepsGlassApart) {
    WornAccessory glasses{.m_kind = AccessoryKind::ROUND_GLASSES, .m_opacity = 0.4f};
    glasses.m_zones[2] = {.m_finish = Finish::GLASS, .m_colour = 0x204060};

    const AccessoryParts parts = accessoryParts(fit(glasses), 0.0f);

    ASSERT_EQ(parts.m_solids.size(), 1u);
    ASSERT_EQ(parts.m_glasses.size(), 1u);
    EXPECT_EQ(parts.m_solids[0].m_mesh.m_name, "round_glasses");
    EXPECT_EQ(parts.m_glasses[0].m_mesh.m_name, "round_glasses_glass");
    EXPECT_EQ(texel(parts.m_colours, parts.m_glasses[0].m_mesh, 0), (std::array{0x20, 0x40, 0x60, 102}));
}

TEST_F(AccessoryPartsTest, ShowsTheColourAndTheFinishThatWereChosen) {
    WornAccessory bangle{.m_kind = AccessoryKind::BANGLE};
    bangle.m_zones.fill({.m_finish = Finish::BRUSHED_METAL, .m_colour = 0xF0C069});

    const AccessoryParts parts = accessoryParts(fit(bangle), 0.0f);

    ASSERT_EQ(parts.m_solids.size(), 1u);
    EXPECT_TRUE(parts.m_glasses.empty());
    EXPECT_EQ(texel(parts.m_colours, parts.m_solids[0].m_mesh, 0), (std::array{0xF0, 0xC0, 0x69, 255}));
    const std::array<int, 4> finish = texel(parts.m_finish, parts.m_solids[0].m_mesh, 0);
    EXPECT_NEAR(finish[1], finishLook(Finish::BRUSHED_METAL).m_roughness * 255.0f, 1.0f);
    EXPECT_EQ(finish[2], 255);
}

TEST_F(AccessoryPartsTest, NamesEachPieceApart) {
    std::vector<FittedAccessory> worn = fit({.m_kind = AccessoryKind::HOOP_EARRING, .m_side = WornSide::BOTH});
    for (const std::uint32_t finger : {3u, 4u}) {
        const std::vector<FittedAccessory> ring = fit({.m_kind = AccessoryKind::GEM_RING, .m_finger = finger});
        worn.insert(worn.end(), ring.begin(), ring.end());
    }

    const AccessoryParts parts = accessoryParts(worn, 0.0f);

    std::vector<std::string> names;
    for (const MovingPart& part : parts.m_solids) {
        names.push_back(part.m_mesh.m_name);
    }
    EXPECT_EQ(
        names,
        (std::vector<std::string>{"hoop_earring_left", "hoop_earring_right", "gem_ring_left", "gem_ring_left_2"}));
}

TEST_F(AccessoryPartsTest, HangsOnTheJointsOfItsPlace) {
    const std::vector<FittedAccessory> worn = fit({.m_kind = AccessoryKind::CROWN});
    const std::optional<std::size_t> head = Testing::bodySpace().findJoint("head");
    ASSERT_TRUE(head.has_value());

    const AccessoryParts parts = accessoryParts(worn, 0.0f);

    for (const Export::Influences& influences : parts.m_solids.at(0).m_mesh.m_influences) {
        EXPECT_EQ(influences.m_joints[0], *head);
        EXPECT_FLOAT_EQ(influences.m_weights[0], 1.0f);
    }
}

}  // namespace
}  // namespace MakersDozen::Creator
