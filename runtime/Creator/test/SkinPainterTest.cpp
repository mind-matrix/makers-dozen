#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <numeric>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/SkinPainter.h"

namespace MakersDozen::Creator {
namespace {

[[nodiscard]] float total(const std::vector<SkinShare>& shares) {
    return std::accumulate(
        shares.begin(), shares.end(), 0.0f, [](float sum, const SkinShare& share) { return sum + share.m_share; });
}

[[nodiscard]] ColourImage plain(std::uint32_t side, std::uint8_t level) {
    return {
        .m_width = side,
        .m_height = side,
        .m_texels = std::vector<std::uint8_t>(static_cast<std::size_t>(side) * side * 4, level)};
}

TEST(SkinSharesTest, NamesOneSkinForOneAncestry) {
    const std::vector<SkinShare> shares =
        skinShares({.m_gender = 1.0f, .m_ageYears = 20.0f, .m_asian = 1.0f, .m_caucasian = 0.0f});

    ASSERT_FALSE(shares.empty());
    EXPECT_EQ(shares.front().m_name, "young_asian_female");
}

TEST(SkinSharesTest, SumToOneWithTheGreatestFirst) {
    const std::vector<SkinShare> shares =
        skinShares({.m_gender = 0.4f, .m_ageYears = 52.0f, .m_african = 0.5f, .m_asian = 0.2f, .m_caucasian = 0.7f});

    EXPECT_NEAR(total(shares), 1.0f, 1.0e-4f);
    EXPECT_TRUE(std::ranges::is_sorted(shares, std::ranges::greater{}, &SkinShare::m_share));
}

TEST(SkinSharesTest, HaveAnAnswerWithoutAnyAncestry) {
    EXPECT_NEAR(total(skinShares({.m_african = 0.0f, .m_asian = 0.0f, .m_caucasian = 0.0f})), 1.0f, 1.0e-4f);
}

TEST(DecodeImageTest, RefusesWhatIsNoImage) {
    EXPECT_FALSE(decodeImage({}).has_value());
    EXPECT_FALSE(decodeImage(std::vector<std::byte>(64, std::byte{7})).has_value());
}

TEST(MipLevelsTest, HalveDownToOneTexel) {
    const std::vector<ColourImage> levels = mipLevels(plain(8, 90), true);

    ASSERT_EQ(levels.size(), 3u);
    EXPECT_EQ(levels[0].m_width, 4u);
    EXPECT_EQ(levels[2].m_width, 1u);
    EXPECT_NEAR(levels[2].m_texels[0], 90, 1);
}

TEST(SkinPainterTest, MixesTheSkinsItWasGiven) {
    SkinPainter painter;
    painter.addSkin("dark", Testing::readData("skins/young_african_male.jpg"));
    painter.addSkin("fair", Testing::readData("skins/young_caucasian_male.jpg"));
    const std::vector<SkinShare> half{{"dark", 0.5f}, {"fair", 0.5f}};
    ASSERT_TRUE(painter.has(half));

    const std::optional<ColourImage> dark = painter.mix(std::vector<SkinShare>{{"dark", 1.0f}});
    const std::optional<ColourImage> fair = painter.mix(std::vector<SkinShare>{{"fair", 1.0f}});
    const std::optional<ColourImage> mixed = painter.mix(half);

    ASSERT_TRUE(dark.has_value() && fair.has_value() && mixed.has_value());
    const std::size_t chest = (static_cast<std::size_t>(mixed->m_width) * 700 + 700) * 4;
    EXPECT_GT(mixed->m_texels[chest], dark->m_texels[chest]);
    EXPECT_LT(mixed->m_texels[chest], fair->m_texels[chest]);
}

TEST(SkinPainterTest, MixesNothingItLacks) {
    SkinPainter painter;
    const std::vector<SkinShare> shares{{"missing", 1.0f}};

    EXPECT_FALSE(painter.has(shares));
    EXPECT_FALSE(painter.mix(shares).has_value());
}

TEST(DrawHairMarksTest, DarkensOnlyAlongTheMark) {
    ColourImage image = plain(64, 200);

    drawHairMarks(
        image,
        std::vector<HairMark>{{.m_root = {0.25f, 0.5f}, .m_along = {0.5f, 0.0f}, .m_strength = 1.0f}},
        {20, 20, 20});

    const auto level = [&](std::size_t x, std::size_t y) { return image.m_texels[(y * 64 + x) * 4]; };
    EXPECT_LT(std::min(level(32, 31), level(32, 32)), 150);
    EXPECT_EQ(level(32, 10), 200);
    EXPECT_EQ(level(4, 32), 200);
}

}  // namespace
}  // namespace MakersDozen::Creator
