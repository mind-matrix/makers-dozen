#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/ColourImage.h"

namespace MakersDozen::Creator {
namespace {

[[nodiscard]] ColourImage plain(std::uint32_t side, std::uint8_t level) {
    return {
        .m_width = side,
        .m_height = side,
        .m_texels = std::vector<std::uint8_t>(static_cast<std::size_t>(side) * side * 4, level)};
}

TEST(DecodeImageTest, ReadsJpegAndPng) {
    const std::optional<ColourImage> detail = decodeImage(Testing::readData("skins/detail.jpg"));
    const std::optional<ColourImage> tones = decodeImage(Testing::readData("skins/tones.png"));

    ASSERT_TRUE(detail.has_value() && tones.has_value());
    EXPECT_EQ(detail->m_texels.size(), static_cast<std::size_t>(detail->m_width) * detail->m_height * 4);
    EXPECT_EQ(tones->m_width, tones->m_height * 2);
}

TEST(DecodeImageTest, RefusesWhatIsNoImage) {
    EXPECT_FALSE(decodeImage({}).has_value());
    EXPECT_FALSE(decodeImage(std::vector<std::byte>(64, std::byte{7})).has_value());
}

TEST(DecodeImageTest, HalvesWhatIsHigherThanAsked) {
    const std::vector<std::byte> file = Testing::readData("skins/tones.png");
    const std::optional<ColourImage> whole = decodeImage(file);
    ASSERT_TRUE(whole.has_value());

    const std::optional<ColourImage> same = decodeImage(file, whole->m_height, true);
    const std::optional<ColourImage> half = decodeImage(file, whole->m_height - 1, true);

    ASSERT_TRUE(same.has_value() && half.has_value());
    EXPECT_EQ(same->m_texels, whole->m_texels);
    EXPECT_EQ(half->m_width, whole->m_width / 2);
    EXPECT_EQ(half->m_height, whole->m_height / 2);
    EXPECT_FALSE(decodeImage({}, 16, true).has_value());
}

TEST(HalvedTest, AveragesColoursAsLightAndValuesAsTheyAre) {
    ColourImage image = plain(2, 0);
    std::fill(image.m_texels.begin(), image.m_texels.begin() + 8, std::uint8_t{255});

    EXPECT_NEAR(halved(image, true).m_texels[0], 188, 1);
    EXPECT_NEAR(halved(image, true).m_texels[3], 128, 1);
    EXPECT_NEAR(halved(image, false).m_texels[0], 128, 1);
}

TEST(MipLevelsTest, HalveDownToOneTexel) {
    const std::vector<ColourImage> levels = mipLevels(plain(8, 90), true);

    ASSERT_EQ(levels.size(), 3u);
    EXPECT_EQ(levels[0].m_width, 4u);
    EXPECT_EQ(levels[2].m_width, 1u);
    EXPECT_NEAR(levels[2].m_texels[0], 90, 1);
}

}  // namespace
}  // namespace MakersDozen::Creator
