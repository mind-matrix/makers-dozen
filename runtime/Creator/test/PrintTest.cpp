#include <gtest/gtest.h>

#include "MakersDozen/Creator/Print.h"

namespace MakersDozen::Creator {
namespace {

TEST(PrintTest, SetsEachValueWithinItsRange) {
    Print print;

    EXPECT_TRUE(setPrintValue(print, "", 2147483646.0));
    EXPECT_TRUE(setPrintValue(print, "Colour", 0x123456));
    EXPECT_TRUE(setPrintValue(print, "Opacity", 3.0));
    EXPECT_TRUE(setPrintValue(print, "Turn", -500.0));
    EXPECT_TRUE(setPrintValue(print, "Mirrored", 1.0));

    EXPECT_EQ(print.m_number, 2147483646u);
    EXPECT_EQ(print.m_colour, 0x123456u);
    EXPECT_FLOAT_EQ(print.m_opacity, 1.0f);
    EXPECT_FLOAT_EQ(print.m_turn, -180.0f);
    EXPECT_TRUE(print.m_isMirrored);
}

TEST(PrintTest, ChangesNothingForWhatItDoesNotKnow) {
    Print print;

    EXPECT_FALSE(setPrintValue(print, "Depth", 1.0));

    EXPECT_EQ(print, Print{});
}

TEST(PrintTest, LiesWhereItIsPut) {
    const PrintPaint paint =
        paintFor({.m_across = 0.05f, .m_down = -0.1f, .m_size = 0.3f, .m_turn = 90.0f}, 4.0f, 2.0f);

    EXPECT_FLOAT_EQ(paint.m_lies.x, 0.05f);
    EXPECT_FLOAT_EQ(paint.m_lies.y, -0.1f);
    EXPECT_FLOAT_EQ(paint.m_lies.z, 0.3f);
    EXPECT_FLOAT_EQ(paint.m_lies.w, 4.0f);
    EXPECT_NEAR(paint.m_turn.x, 0.0f, 1.0e-6f);
    EXPECT_FLOAT_EQ(paint.m_turn.y, 1.0f);
}

TEST(PrintTest, KeepsTheShapeOfItsPicture) {
    const PrintPaint wide = paintFor({}, 0.0f, 2.0f);
    const PrintPaint high = paintFor({.m_isMirrored = true}, 0.0f, 0.5f);

    EXPECT_FLOAT_EQ(wide.m_turn.z, 1.0f);
    EXPECT_FLOAT_EQ(wide.m_turn.w, 0.5f);
    EXPECT_FLOAT_EQ(high.m_turn.z, -0.5f);
    EXPECT_FLOAT_EQ(high.m_turn.w, 1.0f);
}

}  // namespace
}  // namespace MakersDozen::Creator
