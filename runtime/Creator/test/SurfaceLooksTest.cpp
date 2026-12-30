#include <gtest/gtest.h>

#include "MakersDozen/Creator/SurfaceLooks.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

[[nodiscard]] float brightness(const Vec3& colour) {
    return colour.x * 0.2126f + colour.y * 0.7152f + colour.z * 0.0722f;
}

TEST(SurfaceLooksTest, DarkensSkinWithItsTone) {
    const SkinLook fair = skinLook({.m_skinTone = -0.5f}, true);
    const SkinLook dark = skinLook({.m_skinTone = 0.5f}, true);

    EXPECT_GT(brightness(fair.m_pigment.xyz()), brightness(dark.m_pigment.xyz()));
}

TEST(SurfaceLooksTest, CrinklesTheBodyOfTheOldAlone) {
    EXPECT_FLOAT_EQ(skinLook({.m_ageYears = 25.0f, .m_wrinkles = 1.0f}, false).m_relief.x, 0.0f);
    EXPECT_GT(skinLook({.m_ageYears = 75.0f, .m_wrinkles = 1.0f}, false).m_relief.x, 0.1f);
}

TEST(SurfaceLooksTest, HasPoresOnTheHeadAtAnyAge) {
    EXPECT_GT(skinLook({.m_ageYears = 25.0f}, true).m_relief.x, 0.1f);
    EXPECT_FLOAT_EQ(skinLook({.m_ageYears = 25.0f}, true).m_relief.x, skinLook({.m_ageYears = 75.0f}, true).m_relief.x);
}

TEST(SurfaceLooksTest, MakesHairDarkerRedderAndGreyer) {
    const HairInks blond = hairInks({.m_hairDarkness = 0.2f, .m_hairRedness = 0.0f, .m_greying = 0.0f});
    const HairInks black = hairInks({.m_hairDarkness = 0.95f, .m_hairRedness = 0.0f, .m_greying = 0.6f});
    const HairInks red = hairInks({.m_hairDarkness = 0.2f, .m_hairRedness = 0.8f});

    EXPECT_GT(brightness(blond.m_root), 5.0f * brightness(black.m_root));
    EXPECT_GT(red.m_root.x / red.m_root.y, 1.5f * blond.m_root.x / blond.m_root.y);
    EXPECT_FLOAT_EQ(blond.m_greying, 0.0f);
    EXPECT_FLOAT_EQ(black.m_greying, 0.6f);
}

TEST(SurfaceLooksTest, RepeatsAFabricAsOftenAsItFitsOnAGarment) {
    FabricLook cloth;
    cloth.m_tileMetres = 0.05f;

    EXPECT_FLOAT_EQ(clothLook(cloth, 2.0f, 0.0f).m_weave.z, 40.0f);
}

}  // namespace
}  // namespace MakersDozen::Creator
