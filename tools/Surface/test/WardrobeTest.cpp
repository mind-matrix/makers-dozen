#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "MakersDozen/Tools/Surface/Wardrobe.h"

namespace MakersDozen::Tools::Surface {
namespace {

Garment garment(const std::string& id) {
    Garment made;
    made.m_id = id;
    return made;
}

TEST(WardrobeTest, ReadsEveryGarmentOfADirectoryOrderedById) {
    const auto wardrobe = Wardrobe::create(MD_TEST_WARDROBE);
    ASSERT_TRUE(wardrobe) << wardrobe.error().m_message;
    const std::vector<Garment>& garments = wardrobe.value()->garments();
    ASSERT_EQ(garments.size(), 12u);
    EXPECT_EQ(garments[0].m_id, "bob02");
    EXPECT_EQ(garments[11].m_id, "tshirt");
    EXPECT_EQ(garments[11].m_licence, "MIT");
    EXPECT_FALSE(garments[11].m_texture.has_value());
    EXPECT_FALSE(garments[11].m_cutout);
    EXPECT_NEAR(garments[11].m_colour[2], 0.52f, 1.0e-6f);
    EXPECT_EQ(garments[0].m_licence, "CC0 1.0");
    EXPECT_TRUE(garments[0].m_texture.has_value());
    EXPECT_TRUE(garments[0].m_cutout);
}

TEST(WardrobeTest, LoadsAGarmentsNormalAndOcclusionMapsAndRoughness) {
    const auto wardrobe = Wardrobe::create(MD_TEST_WARDROBE);
    ASSERT_TRUE(wardrobe) << wardrobe.error().m_message;
    const Garment* suit = wardrobe.value()->find("male_casualsuit05");
    ASSERT_NE(suit, nullptr);
    ASSERT_TRUE(suit->m_normalMap.has_value());
    ASSERT_TRUE(suit->m_occlusionMap.has_value());
    EXPECT_EQ(suit->m_normalMap->m_width, 2048u);
    EXPECT_FLOAT_EQ(suit->m_roughness, 0.85f);
    const Garment* shoes = wardrobe.value()->find("shoes04");
    ASSERT_NE(shoes, nullptr);
    EXPECT_TRUE(shoes->m_normalMap.has_value());
    EXPECT_FALSE(shoes->m_occlusionMap.has_value());
    EXPECT_FLOAT_EQ(shoes->m_roughness, 0.5f);
}

TEST(WardrobeTest, FindsAGarmentByIdAndNothingElse) {
    const auto wardrobe = Wardrobe::fromGarments({garment("b"), garment("a")});
    ASSERT_TRUE(wardrobe);
    ASSERT_NE(wardrobe.value()->find("a"), nullptr);
    EXPECT_EQ(wardrobe.value()->find("a")->m_id, "a");
    EXPECT_EQ(wardrobe.value()->find("ab"), nullptr);
    EXPECT_EQ(wardrobe.value()->find("c"), nullptr);
    EXPECT_EQ(wardrobe.value()->garments()[0].m_id, "a");
}

TEST(WardrobeTest, RefusesTwoGarmentsWithOneId) {
    const auto wardrobe = Wardrobe::fromGarments({garment("a"), garment("a")});
    ASSERT_FALSE(wardrobe);
    EXPECT_EQ(wardrobe.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

TEST(WardrobeTest, FailsWhenTheDirectoryCannotBeListed) {
    const auto wardrobe = Wardrobe::create(std::string(MD_TEST_WARDROBE) + "/missing");
    ASSERT_FALSE(wardrobe);
    EXPECT_EQ(wardrobe.error().m_code, Common::ToolErrorCode::IO_FAILED);
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
