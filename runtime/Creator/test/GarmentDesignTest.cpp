#include <gtest/gtest.h>

#include <limits>

#include "MakersDozen/Creator/GarmentDesign.h"

namespace MakersDozen::Creator {
namespace {

TEST(GarmentDesignTest, SetsEveryNumberItListsWithinItsRange) {
    for (const DesignNumber& number : designNumbers()) {
        GarmentDesign design;
        ASSERT_TRUE(setDesignValue(design, number.m_name, number.m_most + 10.0f)) << number.m_name;
        EXPECT_FLOAT_EQ(design.*number.m_member, number.m_most) << number.m_name;
        ASSERT_TRUE(setDesignValue(design, number.m_name, number.m_least - 10.0f)) << number.m_name;
        EXPECT_FLOAT_EQ(design.*number.m_member, number.m_least) << number.m_name;
    }
}

TEST(GarmentDesignTest, SetsChoicesAndColours) {
    GarmentDesign design;

    ASSERT_TRUE(setDesignValue(design, "Fabric", 6.0));
    ASSERT_TRUE(setDesignValue(design, "Pattern", 4.0));
    ASSERT_TRUE(setDesignValue(design, "Colour", 0x123456));
    ASSERT_TRUE(setDesignValue(design, "SleeveColour", 0xFFFFFF));

    EXPECT_EQ(design.m_fabric, Fabric::LEATHER);
    EXPECT_EQ(design.m_pattern, ClothPattern::TARTAN);
    EXPECT_EQ(design.m_colour, 0x123456u);
    EXPECT_EQ(design.m_sleeveColour, 0xFFFFFFu);
}

TEST(GarmentDesignTest, SetsEachPictureByItself) {
    GarmentDesign design;

    ASSERT_TRUE(setDesignValue(design, "Picture2", 2147483646.0));
    ASSERT_TRUE(setDesignValue(design, "Picture2Place", 1.0));
    ASSERT_TRUE(setDesignValue(design, "Picture2Size", 0.1));
    ASSERT_TRUE(setDesignValue(design, "Picture8Mirrored", 1.0));

    EXPECT_EQ(design.m_pictures[0], ClothPicture{});
    EXPECT_EQ(design.m_pictures[1].m_print.m_number, 2147483646u);
    EXPECT_EQ(design.m_pictures[1].m_place, PicturePlace::BACK);
    EXPECT_FLOAT_EQ(design.m_pictures[1].m_print.m_size, 0.1f);
    EXPECT_TRUE(design.m_pictures[7].m_print.m_isMirrored);
}

TEST(GarmentDesignTest, ChangesNothingForWhatItCannotSet) {
    GarmentDesign design;

    EXPECT_FALSE(setDesignValue(design, "Buttons", 1.0));
    EXPECT_FALSE(setDesignValue(design, "Picture9", 1.0));
    EXPECT_FALSE(setDesignValue(design, "Picture1Depth", 1.0));
    EXPECT_FALSE(setDesignValue(design, "Colour", std::numeric_limits<double>::quiet_NaN()));

    EXPECT_EQ(design, GarmentDesign{});
}

TEST(GarmentDesignTest, NeedsNoNewPaintWhenOnlyTheFitChanges) {
    const GarmentDesign design;

    EXPECT_TRUE(samePaint(design, {.m_looseness = 1.0f}));
    EXPECT_FALSE(samePaint(design, {.m_colour = 0x000000}));
}

}  // namespace
}  // namespace MakersDozen::Creator
