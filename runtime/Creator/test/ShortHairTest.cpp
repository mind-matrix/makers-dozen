#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/ShortHair.h"

namespace MakersDozen::Creator {
namespace {

class ShortHairTest : public ::testing::Test {
protected:
    const BodyShape m_body = Testing::bodySpace().shape({});
    const std::unique_ptr<Follicles> m_follicles =
        Follicles::create(Testing::bodyFile(), Testing::bodySpace().surface().surfaceSize());
};

TEST_F(ShortHairTest, GrowsTheBeardTheStyleAsksFor) {
    const std::vector<HairRoot> roots = m_follicles->roots(HairGroup::BEARD, m_body);
    const std::vector<bool> bare(m_body.m_surface.m_positions.size(), false);
    const auto count = [&](BeardStyle style, float gender) {
        return growShortHair(HairGroup::BEARD, roots, nullptr, {.m_gender = gender, .m_beardStyle = style}, 1.0f, bare)
            .count();
    };

    EXPECT_EQ(count(BeardStyle::SHAVEN, 0.0f), 0u);
    EXPECT_GT(count(BeardStyle::MOUSTACHE, 0.0f), 0u);
    EXPECT_GT(count(BeardStyle::FULL, 0.0f), count(BeardStyle::MOUSTACHE, 0.0f));
}

TEST_F(ShortHairTest, GrowsNoBodyHairUnderClothes) {
    const std::vector<HairRoot> roots = m_follicles->roots(HairGroup::BODY, m_body);
    const std::size_t size = m_body.m_surface.m_positions.size();
    const CharacterRecipe recipe{.m_bodyHair = 1.0f};

    EXPECT_GT(growShortHair(HairGroup::BODY, roots, nullptr, recipe, 1.0f, std::vector<bool>(size, false)).count(), 0u);
    EXPECT_EQ(growShortHair(HairGroup::BODY, roots, nullptr, recipe, 1.0f, std::vector<bool>(size, true)).count(), 0u);
}

}  // namespace
}  // namespace MakersDozen::Creator
