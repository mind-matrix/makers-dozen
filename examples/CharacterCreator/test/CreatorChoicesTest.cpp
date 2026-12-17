#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <optional>
#include <string>

#include "CreatorChoices.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Ui2d/Layout.h"
#include "MakersDozen/Character/ShapeComponents.h"
#include "TurntableCamera.h"

namespace MakersDozen::CharacterCreator {
namespace {

constexpr float TOLERANCE = 1e-6f;

class CreatorChoicesTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_kit.m_skinTints = {"light", "deep"};
        m_kit.m_outfits = {"denim", "sunset", "forest"};
        m_kit.m_variants = {
            "hero-light-denim",
            "hero-light-sunset",
            "hero-light-forest",
            "hero-deep-denim",
            "hero-deep-sunset",
            "hero-deep-forest"};
    }

    Character::CreatorKitComponent m_kit{};
};

Character::CreatorPick pick(std::size_t skinTint, std::size_t outfit, std::size_t hairStyle = 0) {
    return Character::CreatorPick{.m_skinTint = skinTint, .m_outfit = outfit, .m_hairStyle = hairStyle};
}

TEST_F(CreatorChoicesTest, VariantPackIsTheVariantNameWithThePackExtension) {
    EXPECT_EQ(variantPackPath(m_kit, pick(0, 0)), std::optional<std::string>("hero-light-denim.junk"));
    EXPECT_EQ(variantPackPath(m_kit, pick(1, 2)), std::optional<std::string>("hero-deep-forest.junk"));
    EXPECT_EQ(variantPackPath(m_kit, pick(1, 0)), std::optional<std::string>("hero-deep-denim.junk"));
}

TEST_F(CreatorChoicesTest, VariantPackOfAChoiceTheKitDoesNotOfferIsNone) {
    EXPECT_EQ(variantPackPath(m_kit, pick(2, 0)), std::nullopt);
    EXPECT_EQ(variantPackPath(m_kit, pick(0, 3)), std::nullopt);
    EXPECT_EQ(variantPackPath(m_kit, pick(0, 0, 1)), std::nullopt);
}

TEST_F(CreatorChoicesTest, VariantPackCountsHairStylesWithinEachOutfit) {
    m_kit.m_skinTints = {"light"};
    m_kit.m_outfits = {"denim", "sunset"};
    m_kit.m_hairStyles = {"bob", "short"};
    m_kit.m_variants = {
        "hero-light-denim-bob", "hero-light-denim-short", "hero-light-sunset-bob", "hero-light-sunset-short"};

    EXPECT_EQ(variantPackPath(m_kit, pick(0, 1, 0)), std::optional<std::string>("hero-light-sunset-bob.junk"));
    EXPECT_EQ(variantPackPath(m_kit, pick(0, 0, 1)), std::optional<std::string>("hero-light-denim-short.junk"));
}

TEST_F(CreatorChoicesTest, VariantDescriptionJoinsTheLabelsThePickHas) {
    m_kit.m_skinTintLabels = {"Light", "Deep"};
    m_kit.m_outfitLabels = {"Denim", "Sunset", "Forest"};
    m_kit.m_hairStyleLabels = {"Bob"};

    EXPECT_EQ(variantDescription(m_kit, pick(1, 2, 0)), "Deep, Forest, Bob");
    EXPECT_EQ(variantDescription(m_kit, pick(0, 3, 0)), "Light, Bob");
    EXPECT_EQ(variantDescription(m_kit, pick(5, 0, 1)), "Denim");
    EXPECT_EQ(variantDescription(Character::CreatorKitComponent{}, pick(0, 0)), "");
}

TEST_F(CreatorChoicesTest, SliderValueIsTheFractionAlongTheBar) {
    const Junk::Ui2d::PixelRect bar{.m_x = 100.0f, .m_y = 40.0f, .m_width = 200.0f, .m_height = 20.0f};

    EXPECT_NEAR(sliderValueAt(bar, 150.0f), 0.25f, TOLERANCE);
    EXPECT_NEAR(sliderValueAt(bar, 300.0f), 1.0f, TOLERANCE);
    EXPECT_EQ(sliderValueAt(bar, 20.0f), 0.0f);
    EXPECT_EQ(sliderValueAt(bar, 900.0f), 1.0f);
}

TEST_F(CreatorChoicesTest, SliderValueOfABarWithoutWidthOrANanPositionIsZero) {
    EXPECT_EQ(sliderValueAt({.m_x = 10.0f, .m_width = 0.0f}, 10.0f), 0.0f);
    EXPECT_EQ(sliderValueAt({.m_width = 100.0f}, std::numeric_limits<float>::quiet_NaN()), 0.0f);
}

TEST_F(CreatorChoicesTest, SteppedValueMovesByTheSliderStepWithinTheRange) {
    EXPECT_NEAR(steppedValue(0.5f, 1), 0.55f, TOLERANCE);
    EXPECT_NEAR(steppedValue(0.5f, -2), 0.4f, TOLERANCE);
    EXPECT_EQ(steppedValue(0.02f, -1), 0.0f);
    EXPECT_EQ(steppedValue(0.98f, 2), 1.0f);
}

TEST_F(CreatorChoicesTest, TallPanelLeavesTheAreaLeftOfIt) {
    const ViewArea area = viewAreaBeside(
        {.m_x = 840.0f, .m_y = 0.0f, .m_width = 440.0f, .m_height = 720.0f}, Junk::Core::Vec2{1280.0f, 720.0f});

    EXPECT_NEAR(area.m_size.x, 0.65625f, TOLERANCE);
    EXPECT_NEAR(area.m_size.y, 1.0f, TOLERANCE);
    EXPECT_NEAR(area.m_centre.x, -0.34375f, TOLERANCE);
    EXPECT_NEAR(area.m_centre.y, 0.0f, TOLERANCE);
}

TEST_F(CreatorChoicesTest, WidePanelLeavesTheAreaAboveIt) {
    const ViewArea area = viewAreaBeside(
        {.m_x = 0.0f, .m_y = 850.0f, .m_width = 720.0f, .m_height = 430.0f}, Junk::Core::Vec2{720.0f, 1280.0f});

    EXPECT_NEAR(area.m_size.x, 1.0f, TOLERANCE);
    EXPECT_NEAR(area.m_size.y, 0.6640625f, TOLERANCE);
    EXPECT_NEAR(area.m_centre.x, 0.0f, TOLERANCE);
    EXPECT_NEAR(area.m_centre.y, 0.3359375f, TOLERANCE);
}

TEST_F(CreatorChoicesTest, PanelWithoutAreaLeavesTheWholePicture) {
    const ViewArea empty = viewAreaBeside({.m_x = 840.0f, .m_width = 0.0f, .m_height = 720.0f}, {1280.0f, 720.0f});
    const ViewArea noPicture = viewAreaBeside({.m_width = 10.0f, .m_height = 20.0f}, {0.0f, 720.0f});
    const ViewArea coversAll = viewAreaBeside({.m_width = 1280.0f, .m_height = 1300.0f}, {1280.0f, 720.0f});

    for (const ViewArea& area : {empty, noPicture, coversAll}) {
        EXPECT_EQ(area.m_centre.x, 0.0f);
        EXPECT_EQ(area.m_centre.y, 0.0f);
        EXPECT_EQ(area.m_size.x, 1.0f);
        EXPECT_EQ(area.m_size.y, 1.0f);
    }
}

TEST_F(CreatorChoicesTest, DisplayNameReadsAsWords) {
    EXPECT_EQ(displayName("upper_arm"), "Upper arm");
    EXPECT_EQ(displayName("jump-turn"), "Jump turn");
    EXPECT_EQ(displayName("Wave"), "Wave");
    EXPECT_EQ(displayName(""), "");
}

TEST_F(CreatorChoicesTest, SliderCaptionGivesAWholePercentage) {
    EXPECT_EQ(sliderCaption("height", 0.554f), "Height 55%");
    EXPECT_EQ(sliderCaption("body_fat", 0.0f), "Body fat 0%");
    EXPECT_EQ(sliderCaption("muscle", 1.4f), "Muscle 100%");
}

}  // namespace
}  // namespace MakersDozen::CharacterCreator
