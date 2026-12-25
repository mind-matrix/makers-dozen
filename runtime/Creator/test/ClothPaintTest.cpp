#include <gtest/gtest.h>

#include <array>

#include "MakersDozen/Creator/ClothPaint.h"

namespace MakersDozen::Creator {
namespace {

constexpr std::array<float, GarmentDesign::PICTURES> NO_PICTURES{};

TEST(ClothPaintTest, RepeatsLargerPatternsLessOften) {
    const float fine = patternRepeat({.m_patternSize = 0.0f});
    const float middle = patternRepeat({.m_patternSize = 0.5f});
    const float large = patternRepeat({.m_patternSize = 1.0f});

    EXPECT_GT(fine, 0.004f);
    EXPECT_GT(middle, fine * 2.0f);
    EXPECT_GT(large, middle * 2.0f);
    EXPECT_LT(large, 0.25f);
}

TEST(ClothPaintTest, LaysPicturesWhereTheDesignPutsThem) {
    GarmentDesign design;
    design.m_pictures[1] = {
        .m_number = 7,
        .m_place = PicturePlace::BACK,
        .m_across = 0.05f,
        .m_down = -0.1f,
        .m_size = 0.3f,
        .m_turn = 90.0f};

    const ClothPaint paint = paintFor(design, {}, std::array{0.0f, 2.0f, 0.0f});

    EXPECT_LT(paint.m_pictures[0].w, 0.0f);
    EXPECT_FLOAT_EQ(paint.m_pictures[1].x, 0.05f);
    EXPECT_FLOAT_EQ(paint.m_pictures[1].y, -0.1f);
    EXPECT_FLOAT_EQ(paint.m_pictures[1].z, 0.3f);
    EXPECT_FLOAT_EQ(paint.m_pictures[1].w, 1.0f);
    EXPECT_NEAR(paint.m_turns[1].x, 0.0f, 1.0e-6f);
    EXPECT_FLOAT_EQ(paint.m_turns[1].y, 1.0f);
    EXPECT_FLOAT_EQ(paint.m_turns[1].z, 1.0f);
    EXPECT_FLOAT_EQ(paint.m_turns[1].w, 0.5f);
}

TEST(ClothPaintTest, LeavesOutPicturesThatHaveNotArrived) {
    GarmentDesign design;
    design.m_pictures[0].m_number = 7;

    EXPECT_LT(paintFor(design, {}, NO_PICTURES).m_pictures[0].w, 0.0f);
}

TEST(ClothPaintTest, LaysEveryPanelOut) {
    const GarmentPanels panels{
        .m_side = 1.5f,
        .m_panels = {
            {.m_place = PicturePlace::FRONT, .m_origin = {0.1f, 0.2f}},
            {.m_place = PicturePlace::LEFT_SLEEVE, .m_origin = {-0.3f, 0.4f}}}};

    const ClothPaint paint = paintFor({}, panels, NO_PICTURES);

    EXPECT_FLOAT_EQ(paint.m_colour.w, 1.5f);
    EXPECT_FLOAT_EQ(paint.m_panels[1].x, -0.3f);
    EXPECT_FLOAT_EQ(paint.m_panels[1].y, 0.4f);
    EXPECT_FLOAT_EQ(paint.m_panels[1].z, static_cast<float>(PicturePlace::LEFT_SLEEVE));
}

}  // namespace
}  // namespace MakersDozen::Creator
