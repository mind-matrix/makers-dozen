#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "ArrayFileBuilder.h"
#include "MakersDozen/Creator/GarmentWear.h"

namespace MakersDozen::Creator {
namespace {

/// The file of a garment for hands and forearms with the clearance `clearance`.
std::unique_ptr<ArrayFile> gloveFile(float clearance) {
    return Testing::ArrayFileBuilder()
        .add("layer", std::vector<std::uint8_t>{12})
        .add("parts", std::vector<std::uint16_t>{(1u << 6u) | (1u << 7u)})
        .add("tucksIn", std::vector<std::uint8_t>{1})
        .add("clearance", std::vector<float>{clearance})
        .add("onShoulders", std::vector<float>{0.0f})
        .add("openRings", std::vector<std::uint8_t>{4})
        .build();
}

TEST(GarmentWearTest, ReadsHowAGarmentIsWorn) {
    const std::optional<GarmentWear> wear = readWear(*gloveFile(0.003f));

    ASSERT_TRUE(wear.has_value());
    EXPECT_EQ(wear->m_layer, 12);
    EXPECT_EQ(wear->m_parts, (BodyParts{BodyPart::FOREARMS, BodyPart::HANDS}));
    EXPECT_TRUE(wear->m_tucksIn);
    EXPECT_FLOAT_EQ(wear->m_clearance, 0.003f);
    EXPECT_EQ(wear->m_openRings, 4);
}

TEST(GarmentWearTest, KnowsNothingOfGarmentsThatDoNotTell) {
    const std::unique_ptr<ArrayFile> file =
        Testing::ArrayFileBuilder().add("parts", std::vector<std::uint16_t>{1}).build();

    EXPECT_FALSE(readWear(*file).has_value());
}

TEST(GarmentWearTest, RefusesClearancesThatMakeNoSense) {
    EXPECT_FALSE(readWear(*gloveFile(-0.001f)).has_value());
    EXPECT_FALSE(readWear(*gloveFile(3.0f)).has_value());
}

TEST(GarmentWearTest, CountsLayersNearAnotherAsPartOfIt) {
    const GarmentWear overTheShirt{.m_layer = 43};

    EXPECT_TRUE(overTheShirt.isIn(ClothLayer::TOP));
    EXPECT_FALSE(overTheShirt.isIn(ClothLayer::OUTER));
    EXPECT_TRUE(overTheShirt.isFrom(ClothLayer::TOP));
    EXPECT_FALSE(overTheShirt.isFrom(ClothLayer::OUTER));
}

TEST(BodyPartsTest, SharesPartsThatBothHave) {
    constexpr BodyParts LEGS{BodyPart::THIGHS, BodyPart::SHINS};

    EXPECT_TRUE(LEGS.has(BodyPart::SHINS));
    EXPECT_FALSE(LEGS.has(BodyPart::FEET));
    EXPECT_TRUE(LEGS.shares({BodyPart::FEET, BodyPart::SHINS}));
    EXPECT_FALSE(LEGS.shares({BodyPart::FEET, BodyPart::HIPS}));
}

}  // namespace
}  // namespace MakersDozen::Creator
