#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <numeric>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/SkinPaint.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr std::uint32_t YOUNG_ASIAN_FEMALE = 3;

[[nodiscard]] float total(const std::vector<SkinShare>& shares) {
    return std::accumulate(
        shares.begin(), shares.end(), 0.0f, [](float sum, const SkinShare& share) { return sum + share.m_share; });
}

class SkinPaintTest : public testing::Test {
protected:
    void SetUp() override {
        const std::unique_ptr<ArrayFile> skins = ArrayFile::create(Testing::readData("skins.mdca"));
        const std::unique_ptr<ArrayFile> creases = ArrayFile::create(Testing::readData("creases.mdca"));
        ASSERT_NE(skins, nullptr);
        ASSERT_NE(creases, nullptr);
        m_details = SkinDetails::create(*skins);
        m_creases = Creases::create(*creases);
        ASSERT_NE(m_details, nullptr);
        ASSERT_NE(m_creases, nullptr);
    }

    [[nodiscard]] SkinPaint paint(const CharacterRecipe& recipe, bool isHead = true) const {
        return paintFor(recipe, *m_details, *m_creases, Vec3{0.05f, 0.03f, 0.02f}, isHead, 1024);
    }

    std::unique_ptr<SkinDetails> m_details;
    std::unique_ptr<Creases> m_creases;
};

TEST(SkinSharesTest, TakeOneSkinForOneAncestry) {
    const std::vector<SkinShare> shares =
        skinShares({.m_gender = 1.0f, .m_ageYears = 20.0f, .m_asian = 1.0f, .m_caucasian = 0.0f});

    ASSERT_EQ(shares.size(), 1u);
    EXPECT_EQ(shares.front().m_skin, YOUNG_ASIAN_FEMALE);
}

TEST(SkinSharesTest, SumToOneWithTheGreatestFirst) {
    const std::vector<SkinShare> shares =
        skinShares({.m_gender = 0.4f, .m_ageYears = 52.0f, .m_african = 0.5f, .m_asian = 0.2f, .m_caucasian = 0.7f});

    EXPECT_NEAR(total(shares), 1.0f, 1.0e-4f);
    EXPECT_TRUE(std::ranges::is_sorted(shares, std::ranges::greater{}, &SkinShare::m_share));
}

TEST(SkinSharesTest, NeverBlendMoreThanFit) {
    const std::vector<SkinShare> shares =
        skinShares({.m_gender = 0.5f, .m_ageYears = 37.0f, .m_african = 1.0f, .m_asian = 1.0f, .m_caucasian = 1.0f});

    EXPECT_EQ(shares.size(), MOST_BLENDED);
}

TEST(SkinSharesTest, HaveAnAnswerWithoutAnyAncestry) {
    EXPECT_NEAR(total(skinShares({.m_african = 0.0f, .m_asian = 0.0f, .m_caucasian = 0.0f})), 1.0f, 1.0e-4f);
}

TEST_F(SkinPaintTest, BlendsTheDetailsAsTheSkins) {
    const Vec3 dark = m_details->of({{.m_skin = 0, .m_share = 1.0f}});
    const Vec3 fair = m_details->of({{.m_skin = 4, .m_share = 1.0f}});
    const Vec3 half = m_details->of({{.m_skin = 0, .m_share = 0.5f}, {.m_skin = 4, .m_share = 0.5f}});

    EXPECT_NEAR(half.x, (dark.x + fair.x) * 0.5f, 1.0e-5f);
    EXPECT_NEAR(half.z, (dark.z + fair.z) * 0.5f, 1.0e-5f);
}

TEST_F(SkinPaintTest, PointsAtTheTileOfTheSkin) {
    const SkinPaint paint = this->paint({.m_gender = 1.0f, .m_ageYears = 75.0f, .m_asian = 0.0f, .m_caucasian = 1.0f});

    EXPECT_FLOAT_EQ(paint.m_details.w, 1.0f);
    EXPECT_FLOAT_EQ(paint.m_tones[0].x, 5.0f / 6.0f);
    EXPECT_FLOAT_EQ(paint.m_tones[0].y, 2.0f / 3.0f);
    EXPECT_FLOAT_EQ(paint.m_tones[0].z, 1.0f);
}

TEST_F(SkinPaintTest, ShadesTheScalpUnderHairOnly) {
    const SkinPaint bald = paint({.m_hairStyle = HairStyle::BALD});
    const SkinPaint combed = paint({.m_hairStyle = HairStyle::SIDE_PART});

    EXPECT_LT(bald.m_scalp.x, 0.05f);
    EXPECT_GT(combed.m_scalp.x, 0.4f);
    EXPECT_FLOAT_EQ(bald.m_scalp.w, 0.0f);
    EXPECT_GT(combed.m_scalp.w, 0.5f);
}

TEST_F(SkinPaintTest, KeepsHairFromWhereItReceded) {
    const SkinPaint full = paint({.m_recession = 0.0f});
    const SkinPaint receded = paint({.m_recession = 0.5f});

    EXPECT_LT(full.m_scalp.z, keptRegion(0.0f));
    EXPECT_FLOAT_EQ(receded.m_scalp.z, keptRegion(0.5f));
}

TEST_F(SkinPaintTest, GivesWomenNoBeard) {
    const SkinPaint paint = this->paint({.m_gender = 1.0f, .m_beardStyle = BeardStyle::FULL});

    EXPECT_FLOAT_EQ(paint.m_beard.x, 0.0f);
    EXPECT_FLOAT_EQ(paint.m_beard.y, 0.0f);
}

TEST_F(SkinPaintTest, SpotsAndCrinklesTheBodyWithTheYears) {
    const SkinPaint young = paint({.m_ageYears = 25.0f}, false);
    const SkinPaint old = paint({.m_ageYears = 80.0f}, false);

    EXPECT_FLOAT_EQ(young.m_spots.z, 0.0f);
    EXPECT_GT(old.m_spots.z, 0.1f);
    EXPECT_GT(old.m_spots.w, young.m_spots.w);
    EXPECT_FLOAT_EQ(young.m_folds.x, 0.0f);
    EXPECT_GT(old.m_folds.x, 0.0f);
    EXPECT_GT(old.m_pigment.y, young.m_pigment.y);
}

TEST_F(SkinPaintTest, AgesSunnedSkinMore) {
    const SkinPaint shaded = paint({.m_ageYears = 70.0f, .m_sun = 0.0f}, false);
    const SkinPaint sunned = paint({.m_ageYears = 70.0f, .m_sun = 1.0f}, false);

    EXPECT_GT(sunned.m_spots.z, shaded.m_spots.z * 2.0f);
    EXPECT_GT(sunned.m_pigment.x, shaded.m_pigment.x);
    EXPECT_LT(sunned.m_finish.z, shaded.m_finish.z);
}

TEST_F(SkinPaintTest, TellsWhetherOnlyTheReliefDiffers) {
    const SkinPaint before = paint({});
    SkinPaint relieved = before;
    relieved.m_folds.x += 1.0f;
    SkinPaint coloured = before;
    coloured.m_blood.x += 1.0f;

    EXPECT_TRUE(sameColours(before, relieved));
    EXPECT_FALSE(sameColours(before, coloured));
}

TEST(MarkPaintTest, SaysWhereAMarkLiesAndHowItLooks) {
    const SkinMark mark{
        .m_print = {.m_number = 6}, .m_place = SkinPlace::CHEST, .m_age = 0.25f, .m_width = 0.5f, .m_pattern = 0.75f};
    const LaidMark laid{.m_middle = {0.1f, -0.2f}, .m_stretch = {1.1f, 0.05f, 0.9f}};
    const SkinPaint skin{.m_hair = {0.1f, 0.2f, 0.3f, 0.0f}};

    const MarkPaint paint = paintFor(mark, skin, laid, 1.0f);

    EXPECT_FLOAT_EQ(paint.m_skin.m_hair.y, 0.2f);
    EXPECT_FLOAT_EQ(paint.m_middle.x, 0.1f);
    EXPECT_FLOAT_EQ(paint.m_middle.y, -0.2f);
    EXPECT_FLOAT_EQ(paint.m_stretch.z, 0.9f);
    EXPECT_EQ(paint.m_look, (Junk::Core::Vec4{0.25f, 0.5f, 6.0f, 0.75f}));
}

}  // namespace
}  // namespace MakersDozen::Creator
