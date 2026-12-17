#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Assets/AssetBytes.h"
#include "Junk/Assets/Pack.h"
#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Cook/Cooker.h"
#include "Junk/Render/Entity.h"
#include "Junk/Render/MorphTargets.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Character/CharacterShape.h"
#include "MakersDozen/Character/RagdollComponents.h"
#include "MakersDozen/Character/ShapeComponents.h"
#include "MakersDozen/Tools/Build/CharacterBuilder.h"
#include "MakersDozen/Tools/Gltf/CharacterGltf.h"

namespace MakersDozen::Character {
namespace {

using ::testing::ElementsAre;

constexpr std::string_view KIT_SPEC = R"({
    "formatVersion": 1,
    "name": "kit",
    "textureSize": 128,
    "lod": {"lod0Triangles": 2000},
    "creator": {
        "shape": ["height"],
        "skinTints": [{"name": "light", "label": "Light"}],
        "outfits": [{"name": "tee", "label": "Tee", "clothing": ["tshirt"]}],
        "hairStyles": [{"name": "bob", "label": "Bob", "clothing": ["bob02"]}]
    }
})";

[[nodiscard]] std::optional<std::vector<std::byte>> noResource(const std::string&) {
    return std::nullopt;
}

TEST(CharacterShapeFromBuildTest, ACookedCreatorCharacterReadsAsAShapeAndAKit) {
    auto model = Tools::Character::AnnyModel::create(MD_TEST_ANNY_MODEL);
    ASSERT_TRUE(model) << model.error().m_message;
    auto regions = Tools::Surface::loadImage(
        std::filesystem::path(MD_TEST_ANNY_MODEL).parent_path() / Tools::Build::SKIN_REGIONS_FILE);
    ASSERT_TRUE(regions) << regions.error().m_message;
    auto wardrobe = Tools::Surface::Wardrobe::create(MD_TEST_WARDROBE);
    ASSERT_TRUE(wardrobe) << wardrobe.error().m_message;
    auto spec = Tools::Character::parseCharacterSpec(KIT_SPEC);
    ASSERT_TRUE(spec) << spec.error().m_message;
    const Tools::Build::BuildResources resources{
        .m_model = model.value().get(), .m_skinRegions = &regions.value(), .m_wardrobe = wardrobe.value().get()};
    const auto built = Tools::Build::buildCharacter(spec.value(), resources, ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const auto glb = Tools::Gltf::writeCharacterGlb(built.value().m_asset);
    ASSERT_TRUE(glb) << glb.error().m_message;
    Junk::Cook::CookOptions options;
    options.m_textureMode = Junk::Cook::TextureMode::RGBA8;
    const auto cooked = Junk::Cook::cookScene(
        Junk::Cook::CookInput{.m_asset = glb.value(), .m_readResource = noResource},
        options,
        Junk::Cook::CookResources{.m_jobs = 1});
    ASSERT_TRUE(cooked) << cooked.error().m_message;
    Junk::Assets::PackReadResult pack =
        Junk::Assets::Pack::read(Junk::Assets::OwnedAssetBytes::create(cooked.value().m_pack));
    ASSERT_TRUE(pack) << Junk::Assets::describe(pack.error());

    const auto packNodes = pack.value().nodes();
    const std::unique_ptr<Junk::Render::SceneGraph> scene =
        Junk::Render::SceneGraph::create(static_cast<std::uint32_t>(packNodes.size()));
    const std::unique_ptr<Junk::Components::ComponentRegistry> registry =
        Junk::Components::ComponentRegistry::create(scene.get());
    ASSERT_TRUE(registerShapeComponents(*registry));
    ASSERT_TRUE(registerRagdollComponents(*registry));
    std::vector<Junk::Render::Entity> nodes;
    std::optional<std::size_t> meshNode;
    for (std::size_t node = 0; node < packNodes.size(); ++node) {
        nodes.push_back(scene->createEntity().value());
        if (packNodes[node].m_mesh != Junk::Assets::NO_INDEX &&
            pack.value().morphTargetSet(packNodes[node].m_mesh) != nullptr) {
            meshNode = node;
        }
    }
    ASSERT_TRUE(meshNode.has_value());
    const Junk::Assets::MorphTargetSetRecord& set = *pack.value().morphTargetSet(packNodes[*meshNode].m_mesh);
    ASSERT_TRUE(scene->setComponent(
        nodes[*meshNode], Junk::Render::MorphWeights{.weights = std::vector<float>(set.m_targetCount, 0.0f)}));
    const Junk::Components::InstantiateReport report = registry->instantiate(pack.value(), nodes);
    EXPECT_TRUE(report.m_unknownTypes.empty());
    EXPECT_TRUE(report.m_unknownProperties.empty());
    EXPECT_TRUE(report.m_mismatchedProperties.empty());
    EXPECT_TRUE(report.m_refusedProperties.empty());

    const auto lookup = [&](std::string_view name) -> std::optional<std::uint32_t> {
        for (std::uint32_t target = 0; target < set.m_targetCount; ++target) {
            if (pack.value().name(pack.value().morphTargets()[set.m_firstTarget + target].m_name) == name) {
                return target;
            }
        }
        return std::nullopt;
    };
    const auto shape = CharacterShape::create(*registry, *scene, nodes, nodes[*meshNode], lookup);
    ASSERT_TRUE(shape) << shape.error().m_message;
    EXPECT_THAT(shape.value()->parameters(), ElementsAre("height"));
    EXPECT_FALSE(shape.value()->drivenNodes().empty());
    ASSERT_TRUE(shape.value()->setValue(0, 1.0f));
    EXPECT_THAT(scene->morphWeights(nodes[*meshNode]), ::testing::Contains(1.0f));

    const CreatorKitComponent* kit = findCreatorKit(*registry, nodes);
    ASSERT_NE(kit, nullptr);
    EXPECT_EQ(kit->m_character, "kit");
    EXPECT_THAT(kit->m_skinTintLabels, ElementsAre("Light"));
    EXPECT_THAT(kit->m_outfitLabels, ElementsAre("Tee"));
    EXPECT_THAT(kit->m_hairStyleLabels, ElementsAre("Bob"));
    EXPECT_THAT(kit->m_variants, ElementsAre("kit-tee"));
    EXPECT_THAT(kit->m_hairStyleParts, ElementsAre(0));
    ASSERT_EQ(pack.value().materialVariants().size(), 1u);
    EXPECT_EQ(pack.value().name(pack.value().materialVariants()[0]), "light");
    const auto cutouts =
        std::ranges::count_if(pack.value().materials(), [](const Junk::Assets::MaterialRecord& material) {
            return material.m_alphaMode == Junk::Assets::AlphaMode::MASK && material.m_doubleSided &&
                   material.m_alphaCutoff == 0.5f;
        });
    EXPECT_EQ(cutouts, 1);
}

}  // namespace
}  // namespace MakersDozen::Character
