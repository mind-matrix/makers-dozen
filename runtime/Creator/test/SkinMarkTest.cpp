#include <gtest/gtest.h>

#include "MakersDozen/Creator/SkinMark.h"

namespace MakersDozen::Creator {
namespace {

TEST(SkinMarkTest, SetsEachValueWithinItsRange) {
    SkinMark mark;

    EXPECT_TRUE(setMarkValue(mark, "Place", 12.0));
    EXPECT_TRUE(setMarkValue(mark, "Age", 4.0));
    EXPECT_TRUE(setMarkValue(mark, "Width", -1.0));
    EXPECT_TRUE(setMarkValue(mark, "Pattern", 0.25));

    EXPECT_EQ(mark.m_place, SkinPlace::LEFT_FOREARM);
    EXPECT_FLOAT_EQ(mark.m_age, 1.0f);
    EXPECT_FLOAT_EQ(mark.m_width, 0.0f);
    EXPECT_FLOAT_EQ(mark.m_pattern, 0.25f);
}

TEST(SkinMarkTest, SetsWhatItsPrintHas) {
    SkinMark mark;

    EXPECT_TRUE(setMarkValue(mark, "", 7.0));
    EXPECT_TRUE(setMarkValue(mark, "Turn", 30.0));

    EXPECT_EQ(mark.m_print.m_number, 7u);
    EXPECT_FLOAT_EQ(mark.m_print.m_turn, 30.0f);
}

TEST(SkinMarkTest, ChangesNothingForWhatItDoesNotKnow) {
    SkinMark mark;

    EXPECT_FALSE(setMarkValue(mark, "Depth", 1.0));

    EXPECT_EQ(mark, SkinMark{});
}

}  // namespace
}  // namespace MakersDozen::Creator
