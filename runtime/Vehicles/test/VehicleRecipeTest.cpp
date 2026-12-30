#include <gtest/gtest.h>

#include <limits>
#include <string>

#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Vehicles {
namespace {

TEST(VehicleRecipeTest, SetsEveryNumberItLists) {
    for (const RecipeNumber& number : recipeNumbers()) {
        VehicleRecipe recipe;
        ASSERT_TRUE(setRecipeValue(recipe, number.m_name, number.m_most)) << number.m_name;
        EXPECT_FLOAT_EQ(recipe.*number.m_member, number.m_most) << number.m_name;
        ASSERT_TRUE(setRecipeValue(recipe, number.m_name, number.m_least)) << number.m_name;
        EXPECT_FLOAT_EQ(recipe.*number.m_member, number.m_least) << number.m_name;
    }
}

TEST(VehicleRecipeTest, SetsEveryChoiceItLists) {
    for (const RecipeChoice& choice : recipeChoices()) {
        for (std::uint32_t value = 0; value < choice.m_count; ++value) {
            VehicleRecipe recipe;
            ASSERT_TRUE(setRecipeValue(recipe, choice.m_name, value)) << choice.m_name;
            EXPECT_EQ(recipeValue(recipe, choice.m_name), value) << choice.m_name;
        }
    }
}

TEST(VehicleRecipeTest, NamesWhatItSets) {
    VehicleRecipe recipe;

    EXPECT_TRUE(setRecipeValue(recipe, "body", static_cast<double>(BodyStyle::PICKUP)));
    EXPECT_EQ(recipe.m_body, BodyStyle::PICKUP);
    EXPECT_TRUE(setRecipeValue(recipe, "wheelSize", 0.5));
    EXPECT_FLOAT_EQ(recipe.m_wheelSize, 0.5f);
    EXPECT_TRUE(setRecipeValue(recipe, "caliperColour", 0x123456));
    EXPECT_EQ(recipe.m_caliperColour, 0x123456u);
    EXPECT_TRUE(setRecipeValue(recipe, "steersFromRight", 1.0));
    EXPECT_TRUE(recipe.m_steersFromRight);
}

TEST(VehicleRecipeTest, BringsValuesIntoTheirRange) {
    VehicleRecipe recipe;

    EXPECT_TRUE(setRecipeValue(recipe, "length", 7.0));
    EXPECT_FLOAT_EQ(recipe.m_length, 1.0f);
    EXPECT_TRUE(setRecipeValue(recipe, "dirt", -7.0));
    EXPECT_FLOAT_EQ(recipe.m_dirt, 0.0f);
    EXPECT_TRUE(setRecipeValue(recipe, "body", 99.0));
    EXPECT_EQ(recipe.m_body, BodyStyle::SAILING_YACHT);
    EXPECT_TRUE(setRecipeValue(recipe, "colour", 1.0e12));
    EXPECT_EQ(recipe.m_colour, 0xFFFFFFu);
}

TEST(VehicleRecipeTest, ChangesNothingForWhatItCannotSet) {
    VehicleRecipe recipe;

    EXPECT_FALSE(setRecipeValue(recipe, "wings", 1.0));
    EXPECT_FALSE(setRecipeValue(recipe, "length", std::numeric_limits<double>::quiet_NaN()));
    EXPECT_FALSE(setRecipeValue(recipe, "body", std::numeric_limits<double>::infinity()));
    EXPECT_EQ(recipe, VehicleRecipe{});
    EXPECT_EQ(recipeValue(recipe, "wings"), std::nullopt);
}

TEST(VehicleRecipeTest, WritesOnlyWhatDiffersFromTheUsual) {
    VehicleRecipe recipe;
    EXPECT_EQ(recipeText(recipe), "");

    recipe.m_body = BodyStyle::VAN;
    recipe.m_ownParts[0] = {.m_name = "ladder", .m_mount = Mount::ROOF};

    EXPECT_EQ(recipeText(recipe), "body 6\npart ladder roof\n");
}

TEST(VehicleRecipeTest, ReadsWhatItWrote) {
    VehicleRecipe recipe;
    float value = 0.07f;
    for (const RecipeNumber& number : recipeNumbers()) {
        ASSERT_TRUE(setRecipeValue(recipe, number.m_name, value));
        value += 0.013f;
    }
    for (const RecipeChoice& choice : recipeChoices()) {
        ASSERT_TRUE(setRecipeValue(recipe, choice.m_name, choice.m_count - 1));
    }
    recipe.m_colour = 0xFEDCBA;
    recipe.m_seatColour = 0x010203;
    for (std::size_t index = 0; index < MOST_OWN_PARTS; ++index) {
        recipe.m_ownParts[index] = {
            .m_name = "part" + std::to_string(index),
            .m_mount = static_cast<Mount>(index % static_cast<std::size_t>(Mount::COUNT))};
    }

    EXPECT_EQ(parseRecipe(recipeText(recipe)), recipe);
}

TEST(VehicleRecipeTest, SkipsEmptyLinesAndRemarks) {
    const auto recipe = parseRecipe("# A small one\n\nlength -1\n");

    ASSERT_TRUE(recipe.has_value());
    EXPECT_FLOAT_EQ(recipe->m_length, -1.0f);
}

class UnreadableRecipeTest : public testing::TestWithParam<const char*> {};

TEST_P(UnreadableRecipeTest, IsRefused) {
    EXPECT_EQ(parseRecipe(GetParam()), std::nullopt);
}

INSTANTIATE_TEST_SUITE_P(
    VehicleRecipeTest,
    UnreadableRecipeTest,
    testing::Values(
        "wings 1\n",
        "length\n",
        "length long\n",
        "part ladder\n",
        "part ladder cellar\n",
        "part a roof\npart b roof\npart c roof\npart d roof\npart e roof\npart f roof\npart g roof\npart h roof\n"
        "part i roof\n"));

}  // namespace
}  // namespace MakersDozen::Vehicles
