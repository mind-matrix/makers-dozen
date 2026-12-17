#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Character/ShapeComponents.h"

namespace MakersDozen::Character {
namespace {

using Junk::Components::PropertyValue;
using Strings = std::vector<std::string>;

class ShapeComponentsTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_scene = Junk::Render::SceneGraph::create(4);
        m_registry = Junk::Components::ComponentRegistry::create(m_scene.get());
        ASSERT_TRUE(registerShapeComponents(*m_registry));
        m_entity = m_scene->createEntity().value();
    }

    std::unique_ptr<Junk::Render::SceneGraph> m_scene;
    std::unique_ptr<Junk::Components::ComponentRegistry> m_registry;
    Junk::Render::Entity m_entity{};
};

TEST_F(ShapeComponentsTest, ShapePropertiesBindToTheirFields) {
    ASSERT_TRUE(m_registry->addComponent(m_entity, "md.CharacterShape"));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity, "md.CharacterShape", "parameters", PropertyValue{Strings{"height", "weight"}}));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity, "md.CharacterShape", "values", PropertyValue{std::vector<double>{0.25, 0.75}}));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity, "md.CharacterShape", "raiseTargets", PropertyValue{Strings{"height_raise", ""}}));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity, "md.CharacterShape", "lowerTargets", PropertyValue{Strings{"height_lower", "weight_lower"}}));

    const CharacterShapeComponent* shape = m_registry->get<CharacterShapeComponent>(m_entity);
    ASSERT_NE(shape, nullptr);
    EXPECT_EQ(shape->m_parameters, (Strings{"height", "weight"}));
    EXPECT_EQ(shape->m_values, (std::vector<float>{0.25f, 0.75f}));
    EXPECT_EQ(shape->m_raiseTargets, (Strings{"height_raise", ""}));
    EXPECT_EQ(shape->m_lowerTargets, (Strings{"height_lower", "weight_lower"}));
}

TEST_F(ShapeComponentsTest, BoneShapePropertiesBindToTheirFields) {
    ASSERT_TRUE(m_registry->addComponent(m_entity, "md.BoneShape"));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.BoneShape", "targets", PropertyValue{Strings{"height_raise"}}));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity,
        "md.BoneShape",
        "offsets",
        PropertyValue{std::vector<Junk::Core::Vec3>{Junk::Core::Vec3{0.0f, 0.125f, 0.0f}}}));

    const BoneShapeComponent* bone = m_registry->get<BoneShapeComponent>(m_entity);
    ASSERT_NE(bone, nullptr);
    EXPECT_EQ(bone->m_targets, (Strings{"height_raise"}));
    EXPECT_EQ(bone->m_offsets, (std::vector<Junk::Core::Vec3>{Junk::Core::Vec3{0.0f, 0.125f, 0.0f}}));
}

TEST_F(ShapeComponentsTest, CreatorKitPropertiesBindToTheirFields) {
    ASSERT_TRUE(m_registry->addComponent(m_entity, "md.CreatorKit"));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.CreatorKit", "character", PropertyValue{std::string("hero")}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.CreatorKit", "skinTints", PropertyValue{Strings{"light"}}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.CreatorKit", "skinTintLabels", PropertyValue{Strings{"Light"}}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.CreatorKit", "outfits", PropertyValue{Strings{"a", "b"}}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.CreatorKit", "outfitLabels", PropertyValue{Strings{"A", "B"}}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.CreatorKit", "hairStyles", PropertyValue{Strings{"bob"}}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.CreatorKit", "hairStyleLabels", PropertyValue{Strings{"Bob"}}));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity, "md.CreatorKit", "variants", PropertyValue{Strings{"hero-light-a", "hero-light-b"}}));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity, "md.CreatorKit", "hairStyleParts", PropertyValue{std::vector<std::int64_t>{2, 12}}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.CreatorKit", "skinTint", PropertyValue{std::int64_t{0}}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.CreatorKit", "outfit", PropertyValue{std::int64_t{1}}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.CreatorKit", "hairStyle", PropertyValue{std::int64_t{2}}));

    const CreatorKitComponent* kit = m_registry->get<CreatorKitComponent>(m_entity);
    ASSERT_NE(kit, nullptr);
    EXPECT_EQ(kit->m_character, "hero");
    EXPECT_EQ(kit->m_skinTints, (Strings{"light"}));
    EXPECT_EQ(kit->m_skinTintLabels, (Strings{"Light"}));
    EXPECT_EQ(kit->m_outfits, (Strings{"a", "b"}));
    EXPECT_EQ(kit->m_outfitLabels, (Strings{"A", "B"}));
    EXPECT_EQ(kit->m_variants, (Strings{"hero-light-a", "hero-light-b"}));
    EXPECT_EQ(kit->m_hairStyleParts, (std::vector<std::int64_t>{2, 12}));
    EXPECT_EQ(kit->m_skinTint, 0);
    EXPECT_EQ(kit->m_outfit, 1);
    EXPECT_EQ(kit->m_hairStyles, (Strings{"bob"}));
    EXPECT_EQ(kit->m_hairStyleLabels, (Strings{"Bob"}));
    EXPECT_EQ(kit->m_hairStyle, 2);
}

TEST_F(ShapeComponentsTest, RegisteringTwiceFails) {
    EXPECT_FALSE(registerShapeComponents(*m_registry));
}

TEST_F(ShapeComponentsTest, FindsTheFirstNodeCarryingACreatorKit) {
    const Junk::Render::Entity second = m_scene->createEntity().value();
    CreatorKitComponent kit;
    kit.m_character = "second";
    ASSERT_NE(m_registry->add(second, kit), nullptr);
    const std::vector<Junk::Render::Entity> nodes{m_entity, second};

    const CreatorKitComponent* found = findCreatorKit(*m_registry, nodes);

    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->m_character, "second");
    EXPECT_EQ(findCreatorKit(*m_registry, std::vector<Junk::Render::Entity>{m_entity}), nullptr);
}

CreatorPick pick(std::size_t skinTint, std::size_t outfit, std::size_t hairStyle = 0) {
    return CreatorPick{.m_skinTint = skinTint, .m_outfit = outfit, .m_hairStyle = hairStyle};
}

TEST(CreatorVariantTest, EachOutfitIsOneCharacterShowingEverySkinTintAndHairStyle) {
    CreatorKitComponent kit;
    kit.m_skinTints = {"light", "deep"};
    kit.m_outfits = {"red", "blue", "green"};
    kit.m_hairStyles = {"bob", "short"};
    kit.m_variants = {"r", "b", "g"};

    EXPECT_EQ(creatorVariant(kit, pick(0, 0)), std::optional<std::size_t>{0});
    EXPECT_EQ(creatorVariant(kit, pick(1, 2, 1)), std::optional<std::size_t>{2});
    EXPECT_EQ(creatorVariant(kit, pick(2, 0)), std::nullopt);
    EXPECT_EQ(creatorVariant(kit, pick(0, 3)), std::nullopt);
    EXPECT_EQ(creatorVariant(kit, pick(0, 0, 2)), std::nullopt);
    kit.m_variants.pop_back();
    EXPECT_EQ(creatorVariant(kit, pick(0, 2)), std::nullopt);
}

TEST(CreatorHiddenPartsTest, HidesThePartsOfTheOtherHairStylesButNotThoseItShares) {
    CreatorKitComponent kit;
    kit.m_hairStyleParts = {0b0110, 0b1000, 0b0011};

    EXPECT_EQ(creatorHiddenParts(kit, 0), 0b1001u);
    EXPECT_EQ(creatorHiddenParts(kit, 1), 0b0111u);
    EXPECT_EQ(creatorHiddenParts(kit, 2), 0b1100u);
    EXPECT_EQ(creatorHiddenParts(kit, 3), 0u);
}

TEST(CreatorHiddenPartsTest, ReachesTheLastPartAMeshCanHide) {
    CreatorKitComponent kit;
    kit.m_hairStyleParts = {std::numeric_limits<std::int64_t>::min(), 1};

    EXPECT_EQ(creatorHiddenParts(kit, 1), std::uint64_t{1} << 63);
}

TEST(CreatorVariantTest, AKitWithoutChoicesOffersItsOneCharacter) {
    CreatorKitComponent kit;
    kit.m_variants = {"plain"};

    EXPECT_EQ(creatorVariant(kit, pick(0, 0)), std::optional<std::size_t>{0});
    EXPECT_EQ(creatorVariant(kit, pick(1, 0)), std::nullopt);
    EXPECT_EQ(creatorVariant(CreatorKitComponent{}, pick(0, 0)), std::nullopt);
}

TEST(CreatorVariantTest, TheKitsOwnPickReadsNegativeIndicesAsTheFirst) {
    CreatorKitComponent kit;
    kit.m_skinTint = 2;
    kit.m_outfit = -1;
    kit.m_hairStyle = 1;

    EXPECT_EQ(creatorPickOf(kit), pick(2, 0, 1));
}

}  // namespace
}  // namespace MakersDozen::Character
