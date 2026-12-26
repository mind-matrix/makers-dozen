#include <gtest/gtest.h>

#include <limits>

#include "MakersDozen/Creator/CharacterRecipe.h"

namespace MakersDozen::Creator {
namespace {

TEST(CharacterRecipeTest, SetsEveryNumberItLists) {
    for (const RecipeNumber& number : recipeNumbers()) {
        CharacterRecipe recipe;
        ASSERT_TRUE(setRecipeValue(recipe, number.m_name, number.m_most)) << number.m_name;
        EXPECT_FLOAT_EQ(recipe.*number.m_member, number.m_most) << number.m_name;
        ASSERT_TRUE(setRecipeValue(recipe, number.m_name, number.m_least)) << number.m_name;
        EXPECT_FLOAT_EQ(recipe.*number.m_member, number.m_least) << number.m_name;
    }
}

TEST(CharacterRecipeTest, BringsNumbersIntoTheirRange) {
    CharacterRecipe recipe;

    EXPECT_TRUE(setRecipeValue(recipe, "muscle", 7.0));
    EXPECT_FLOAT_EQ(recipe.m_muscle, 1.0f);
    EXPECT_TRUE(setRecipeValue(recipe, "noseWidth", -7.0));
    EXPECT_FLOAT_EQ(recipe.m_noseWidth, -1.0f);
}

TEST(CharacterRecipeTest, DescribesAdultsOnly) {
    CharacterRecipe recipe;

    EXPECT_TRUE(setRecipeValue(recipe, "age", 5.0));
    EXPECT_FLOAT_EQ(recipe.m_ageYears, 18.0f);
}

TEST(CharacterRecipeTest, SetsStylesAndColours) {
    CharacterRecipe recipe;

    EXPECT_TRUE(setRecipeValue(recipe, "hairStyle", static_cast<double>(HairStyle::AFRO)));
    EXPECT_EQ(recipe.m_hairStyle, HairStyle::AFRO);
    EXPECT_TRUE(setRecipeValue(recipe, "bottom", static_cast<double>(BottomGarment::SKIRT)));
    EXPECT_EQ(recipe.m_bottom, BottomGarment::SKIRT);
    EXPECT_TRUE(setRecipeValue(recipe, "topColour", 0x123456));
    EXPECT_EQ(recipe.m_topDesign.m_colour, 0x123456u);
}

TEST(CharacterRecipeTest, ChangesNothingForWhatItCannotSet) {
    CharacterRecipe recipe;

    EXPECT_FALSE(setRecipeValue(recipe, "wings", 1.0));
    EXPECT_FALSE(setRecipeValue(recipe, "muscle", std::numeric_limits<double>::quiet_NaN()));
    EXPECT_FALSE(setRecipeValue(recipe, "hairStyle", std::numeric_limits<double>::infinity()));
    EXPECT_EQ(recipe, CharacterRecipe{});
}

TEST(CharacterRecipeTest, DesignsEachGarmentApart) {
    CharacterRecipe recipe;

    ASSERT_TRUE(setRecipeValue(recipe, "topPattern", 5.0));
    ASSERT_TRUE(setRecipeValue(recipe, "bottomFabric", 2.0));
    ASSERT_TRUE(setRecipeValue(recipe, "outer", 3.0));
    ASSERT_TRUE(setRecipeValue(recipe, "outerColour", 0x123456));

    EXPECT_EQ(recipe.m_topDesign.m_pattern, ClothPattern::DOTS);
    EXPECT_EQ(recipe.m_topDesign.m_fabric, Fabric::COTTON);
    EXPECT_EQ(recipe.m_bottomDesign.m_fabric, Fabric::DENIM);
    EXPECT_EQ(recipe.m_bottomDesign.m_pattern, ClothPattern::PLAIN);
    EXPECT_EQ(recipe.m_outer, Outerwear::SUIT_JACKET);
    EXPECT_EQ(recipe.m_outerDesign.m_colour, 0x123456u);
}

TEST(CharacterRecipeTest, TellsTattoosAndScarsApart) {
    CharacterRecipe recipe;

    EXPECT_TRUE(setRecipeValue(recipe, "tattoo12", 7.0));
    EXPECT_TRUE(setRecipeValue(recipe, "tattoo12Place", 21.0));
    EXPECT_TRUE(setRecipeValue(recipe, "scar2", 3.0));
    EXPECT_TRUE(setRecipeValue(recipe, "scar2Age", 0.8));

    EXPECT_EQ(recipe.m_tattoos[11].m_print.m_number, 7u);
    EXPECT_EQ(recipe.m_tattoos[11].m_place, SkinPlace::RIGHT_FOOT);
    EXPECT_EQ(recipe.m_scars[1].m_print.m_number, 3u);
    EXPECT_FLOAT_EQ(recipe.m_scars[1].m_age, 0.8f);
}

TEST(CharacterRecipeTest, HoldsOnlySoManyMarks) {
    CharacterRecipe recipe;

    EXPECT_FALSE(setRecipeValue(recipe, "tattoo13", 1.0));
    EXPECT_FALSE(setRecipeValue(recipe, "scar9", 1.0));
    EXPECT_FALSE(setRecipeValue(recipe, "accessory17", 1.0));
    EXPECT_EQ(recipe, CharacterRecipe{});
}

TEST(CharacterRecipeTest, WearsEachAccessoryItsOwnWay) {
    CharacterRecipe recipe;

    EXPECT_TRUE(setRecipeValue(recipe, "accessory1", static_cast<double>(AccessoryKind::CHOKER)));
    EXPECT_TRUE(setRecipeValue(recipe, "accessory16", static_cast<double>(AccessoryKind::ROUND_WATCH)));
    EXPECT_TRUE(setRecipeValue(recipe, "accessory16Side", 1.0));
    EXPECT_TRUE(setRecipeValue(recipe, "accessory16Colour2", 0x4A2C1C));

    EXPECT_EQ(recipe.m_accessories[0].m_kind, AccessoryKind::CHOKER);
    EXPECT_EQ(recipe.m_accessories[15].m_kind, AccessoryKind::ROUND_WATCH);
    EXPECT_EQ(recipe.m_accessories[15].m_side, WornSide::RIGHT);
    EXPECT_EQ(recipe.m_accessories[15].m_zones[1].m_colour, 0x4A2C1Cu);
    EXPECT_EQ(recipe.m_accessories[0].m_side, WornSide::LEFT);
}

TEST(CharacterRecipeTest, TintsOwnGarments) {
    CharacterRecipe recipe;

    EXPECT_TRUE(setRecipeValue(recipe, "garment1Tint", 0x336699));
    EXPECT_TRUE(setRecipeValue(recipe, "garment8Tint", 0xFF0000));
    EXPECT_FALSE(setRecipeValue(recipe, "garment9Tint", 0xFF0000));
    EXPECT_FALSE(setRecipeValue(recipe, "garment1Size", 1.0));

    EXPECT_EQ(recipe.m_garments[0].m_tint, 0x336699u);
    EXPECT_EQ(recipe.m_garments[7].m_tint, 0xFF0000u);
}

TEST(CharacterRecipeTest, OnlyCloseBottomsGoUnderADress) {
    EXPECT_EQ(
        wornBottom({.m_top = TopGarment::DRESS, .m_bottom = BottomGarment::SKIRT}), BottomGarment::CYCLING_SHORTS);
    EXPECT_EQ(wornBottom({.m_top = TopGarment::DRESS, .m_bottom = BottomGarment::LEGGINGS}), BottomGarment::LEGGINGS);
    EXPECT_EQ(wornBottom({.m_top = TopGarment::TEE, .m_bottom = BottomGarment::SKIRT}), BottomGarment::SKIRT);
}

TEST(CharacterRecipeTest, OnlyAMansChestGoesBare) {
    CharacterRecipe recipe{.m_gender = 0.0f, .m_top = TopGarment::NONE};
    EXPECT_EQ(wornTop(recipe), TopGarment::NONE);

    recipe.m_gender = 0.31f;
    EXPECT_EQ(wornTop(recipe), TopGarment::TEE);
}

}  // namespace
}  // namespace MakersDozen::Creator
