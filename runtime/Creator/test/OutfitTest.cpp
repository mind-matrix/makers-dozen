#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "MakersDozen/Creator/Outfit.h"

namespace MakersDozen::Creator {
namespace {

/// The files of what a man with a T-shirt, jeans and shoes wears together with the garments `own`.
class OutfitTest : public testing::Test {
protected:
    OutfitTest() {
        m_recipe.m_gender = 0.0f;
        m_recipe.m_top = TopGarment::TEE;
        m_recipe.m_bottom = BottomGarment::JEANS;
    }

    void own(std::string name, const GarmentWear& wear) {
        m_recipe.m_garments[m_wears.size()].m_name = name;
        m_wears.emplace("clothes/" + std::move(name), wear);
    }

    [[nodiscard]] std::vector<OutfitPiece> outfit() const {
        return outfitOf(m_recipe, [this](const std::string& files) {
            const auto wear = m_wears.find(files);
            return wear == m_wears.end() ? nullptr : &wear->second;
        });
    }

    [[nodiscard]] static bool wears(const std::vector<OutfitPiece>& outfit, ClothSlot slot) {
        return std::ranges::any_of(outfit, [&](const OutfitPiece& piece) { return piece.is(slot); });
    }

    CharacterRecipe m_recipe;
    std::map<std::string, GarmentWear> m_wears;
};

TEST_F(OutfitTest, GoesFromTheSkinOutwards) {
    own("gloves", {.m_layer = 10, .m_parts = {BodyPart::HANDS}});
    own("belt", {.m_layer = 45, .m_parts = {BodyPart::HIPS}});

    std::vector<std::string> names;
    std::ranges::transform(
        outfit(), std::back_inserter(names), [](const OutfitPiece& piece) { return std::string(piece.name()); });

    EXPECT_EQ(names, (std::vector<std::string>{"teeth", "gloves", "trainers", "jeans", "tee", "belt"}));
}

TEST_F(OutfitTest, WearsAGamesTopInPlaceOfTheCreators) {
    own("jersey", {.m_layer = 40, .m_parts = {BodyPart::CHEST, BodyPart::WAIST}});

    EXPECT_FALSE(wears(outfit(), ClothSlot::TOP));
    EXPECT_TRUE(wears(outfit(), ClothSlot::BOTTOM));
}

TEST_F(OutfitTest, KeepsTheCreatorsTopUnderAGamesArmour) {
    own("cuirass", {.m_layer = 55, .m_parts = {BodyPart::CHEST, BodyPart::WAIST}});

    EXPECT_TRUE(wears(outfit(), ClothSlot::TOP));
}

TEST_F(OutfitTest, KeepsTheTopWithAScarfInItsLayer) {
    own("scarf", {.m_layer = 42, .m_parts = {BodyPart::NECK}});

    EXPECT_TRUE(wears(outfit(), ClothSlot::TOP));
}

TEST_F(OutfitTest, KeepsWomenDressedWithoutATopUntilSomethingElseCoversTheChest) {
    m_recipe.m_gender = 1.0f;
    m_recipe.m_top = TopGarment::NONE;
    const bool withoutArmour = wears(outfit(), ClothSlot::TOP);

    own("cuirass", {.m_layer = 55, .m_parts = {BodyPart::CHEST, BodyPart::WAIST}});

    EXPECT_TRUE(withoutArmour);
    EXPECT_TRUE(coversChest(outfit()));
}

TEST_F(OutfitTest, LeavesOutGarmentsNothingIsKnownAbout) {
    m_recipe.m_garments[0].m_name = "cape";

    EXPECT_TRUE(std::ranges::none_of(outfit(), &OutfitPiece::isOwn));
}

TEST_F(OutfitTest, StandsOffTheShouldersAsFarAsItsThickestGarment) {
    const float before = standsOffShoulders(outfit());

    own("cuirass", {.m_layer = 55, .m_parts = {BodyPart::CHEST}, .m_onShoulders = 0.05f});

    EXPECT_LT(before, 0.05f);
    EXPECT_FLOAT_EQ(standsOffShoulders(outfit()), 0.05f);
}

TEST_F(OutfitTest, HoldsTopsTogetherUnderWhatCoversTheChest) {
    own("cuirass", {.m_layer = 55, .m_parts = {BodyPart::CHEST}});
    const std::vector<OutfitPiece> outfit = this->outfit();
    const auto indexOf = [&](ClothSlot slot) {
        return static_cast<std::size_t>(
            std::ranges::find(outfit, static_cast<std::size_t>(slot), &OutfitPiece::m_place) - outfit.begin());
    };

    EXPECT_TRUE(isHeldTogether(outfit, indexOf(ClothSlot::TOP)));
    EXPECT_FALSE(isHeldTogether(outfit, indexOf(ClothSlot::BOTTOM)));
    EXPECT_FALSE(isHeldTogether(outfit, outfit.size() - 1));
}

}  // namespace
}  // namespace MakersDozen::Creator
