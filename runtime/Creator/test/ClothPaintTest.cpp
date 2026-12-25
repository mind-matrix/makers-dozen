#include <gtest/gtest.h>

#include <array>

#include "MakersDozen/Creator/ClothPaint.h"

namespace MakersDozen::Creator {
namespace {

TEST(ClothPaintTest, RepeatsLargerPatternsLessOften) {
    const float fine = patternRepeat({.m_patternSize = 0.0f});
    const float middle = patternRepeat({.m_patternSize = 0.5f});
    const float large = patternRepeat({.m_patternSize = 1.0f});

    EXPECT_GT(fine, 0.004f);
    EXPECT_GT(middle, fine * 2.0f);
    EXPECT_GT(large, middle * 2.0f);
    EXPECT_LT(large, 0.25f);
}

TEST(ClothPaintTest, PrintsAPictureOnItsPlaceOfTheSameCloth) {
    const GarmentPanels panels{.m_side = 1.5f, .m_panels = {{.m_place = PicturePlace::BACK, .m_origin = {0.1f, 0.2f}}}};
    const GarmentDesign design{.m_fabric = Fabric::DENIM, .m_wear = 0.5f};

    const ClothPrintPaint print = paintFor({.m_place = PicturePlace::BACK}, design, panels, 1.0f);

    EXPECT_FLOAT_EQ(print.m_print.m_lies.w, static_cast<float>(PicturePlace::BACK));
    EXPECT_FLOAT_EQ(print.m_cloth.x, 1.5f);
    EXPECT_FLOAT_EQ(print.m_cloth.y, paintFor(design, panels).m_sleeves.w);
    EXPECT_FLOAT_EQ(print.m_panels[0].z, static_cast<float>(PicturePlace::BACK));
}

TEST(ClothPaintTest, FadesClothTheMoreItIsWorn) {
    const float fresh = paintFor(GarmentDesign{.m_wear = 0.0f}, {}).m_sleeves.w;
    const float old = paintFor(GarmentDesign{.m_wear = 1.0f}, {}).m_sleeves.w;

    EXPECT_FLOAT_EQ(fresh, 0.0f);
    EXPECT_GT(old, 1.0f);
}

TEST(ClothPaintTest, TurnsThePatternClockwise) {
    const ClothPaint paint = paintFor(GarmentDesign{.m_patternTurn = 90.0f}, {});

    EXPECT_NEAR(paint.m_turn.x, 0.0f, 1.0e-6f);
    EXPECT_FLOAT_EQ(paint.m_turn.y, 1.0f);
}

TEST(ClothPaintTest, LaysEveryPanelOut) {
    const GarmentPanels panels{
        .m_side = 1.5f,
        .m_panels = {
            {.m_place = PicturePlace::FRONT, .m_origin = {0.1f, 0.2f}},
            {.m_place = PicturePlace::LEFT_SLEEVE, .m_origin = {-0.3f, 0.4f}}}};

    const ClothPaint paint = paintFor(GarmentDesign{}, panels);

    EXPECT_FLOAT_EQ(paint.m_colour.w, 1.5f);
    EXPECT_FLOAT_EQ(paint.m_panels[1].x, -0.3f);
    EXPECT_FLOAT_EQ(paint.m_panels[1].y, 0.4f);
    EXPECT_FLOAT_EQ(paint.m_panels[1].z, static_cast<float>(PicturePlace::LEFT_SLEEVE));
}

}  // namespace
}  // namespace MakersDozen::Creator
