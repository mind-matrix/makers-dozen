#include <gtest/gtest.h>

#include <algorithm>
#include <memory>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/HairGroom.h"
#include "MakersDozen/Creator/HairShade.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr float CLOTHING = 0.010f;

class HairGroomTest : public ::testing::Test {
protected:
    [[nodiscard]] float eyeHeight() const {
        return m_body.m_eyes[0].m_centre.y;
    }

    [[nodiscard]] ScalpGroom comb(const CharacterRecipe& recipe) const {
        return combScalp(m_roots, m_skin, recipe, eyeHeight(), 1.0f, CLOTHING);
    }

    /// The height under which a tenth of the strands end.
    [[nodiscard]] static float lowTips(const ScalpGroom& groom) {
        std::vector<float> tips;
        for (std::size_t index = 0; index < groom.m_strands.count(); ++index) {
            tips.push_back(groom.m_strands.strand(index).back().y);
        }
        std::ranges::sort(tips);
        return tips[tips.size() / 10];
    }

    const BodyShape m_body = Testing::bodySpace().shape({});
    const std::unique_ptr<Follicles> m_follicles =
        Follicles::create(Testing::bodyFile(), Testing::bodySpace().surface().surfaceSize());
    const std::vector<HairRoot> m_roots = m_follicles->roots(HairGroup::SCALP, m_body);
    const DistanceField m_skin{
        m_body.m_surface.m_positions,
        m_body.m_surface.m_normals,
        std::vector<bool>(m_body.m_surface.m_positions.size(), true),
        Vec3{-0.30f, eyeHeight() - 0.62f, -0.30f},
        Vec3{0.30f, eyeHeight() + 0.20f, 0.30f},
        0.011f};
};

TEST_F(HairGroomTest, LeavesABaldHeadBare) {
    EXPECT_EQ(comb({.m_hairStyle = HairStyle::BALD}).m_strands.count(), 0u);
}

TEST_F(HairGroomTest, GrowsEveryStyleFromTheScalpAndOutOfTheSkin) {
    for (std::uint32_t style = 1; style < static_cast<std::uint32_t>(HairStyle::COUNT); ++style) {
        const ScalpGroom groom = comb({.m_hairStyle = static_cast<HairStyle>(style)});
        ASSERT_GT(groom.m_strands.count(), 1000u) << style;
        ASSERT_EQ(groom.m_centres.size(), groom.m_strands.m_points.size());
        std::size_t under = 0;
        for (std::size_t index = 0; index < groom.m_strands.count(); ++index) {
            const std::span<const Vec3> strand = groom.m_strands.strand(index);
            ASSERT_LT(length(strand.front() - m_roots[groom.m_strands.m_roots[index]].m_position), 1.0e-4f);
            under += std::ranges::count_if(
                strand.subspan(1), [&](const Vec3& point) { return m_skin.at(point).m_distance < -0.003f; });
        }
        EXPECT_LT(static_cast<float>(under), 0.01f * static_cast<float>(groom.m_strands.m_points.size())) << style;
    }
}

TEST_F(HairGroomTest, GrowsLongerHairLower) {
    const float shorter = lowTips(comb({.m_hairStyle = HairStyle::LONG, .m_hairLength = 0.0f}));
    const float longer = lowTips(comb({.m_hairStyle = HairStyle::LONG, .m_hairLength = 1.0f}));

    EXPECT_LT(longer, shorter - 0.10f);
}

TEST_F(HairGroomTest, OnlyLetsLongHairSwing) {
    EXPECT_TRUE(comb({.m_hairStyle = HairStyle::LONG}).m_handling.m_swings);
    EXPECT_FALSE(comb({.m_hairStyle = HairStyle::BUZZ}).m_handling.m_swings);
    EXPECT_TRUE(comb({.m_hairStyle = HairStyle::PONYTAIL}).m_handling.m_tie.has_value());
}

TEST_F(HairGroomTest, ThinsWithDensityAndRecession) {
    const std::size_t full = comb({.m_hairStyle = HairStyle::CROP, .m_hairDensity = 1.0f}).m_strands.count();

    EXPECT_LT(comb({.m_hairStyle = HairStyle::CROP, .m_hairDensity = 0.2f}).m_strands.count(), full);
}

TEST_F(HairGroomTest, CombsTheSameHairTwice) {
    const CharacterRecipe recipe{.m_hairStyle = HairStyle::WAVY};

    EXPECT_EQ(comb(recipe).m_strands.m_starts, comb(recipe).m_strands.m_starts);
    EXPECT_FLOAT_EQ(comb(recipe).m_strands.m_points.back().x, comb(recipe).m_strands.m_points.back().x);
}

TEST_F(HairGroomTest, ShadesWhatLiesUnderTheHair) {
    const HairShade shade(comb({.m_hairStyle = HairStyle::LONG}).m_strands);
    const Vec3 above{0.0f, m_body.m_height + 0.10f, 0.0f};
    float seen = 0.0f;
    for (const HairRoot& root : m_roots) {
        seen += shade.seen(root.m_position, root.m_normal) / static_cast<float>(m_roots.size());
    }

    EXPECT_LT(seen, 0.6f);
    EXPECT_FLOAT_EQ(shade.seen(above, {0.0f, 1.0f, 0.0f}), 1.0f);
    EXPECT_FLOAT_EQ(HairShade{}.seen(m_roots.front().m_position, m_roots.front().m_normal), 1.0f);
}

TEST_F(HairGroomTest, GrowsTheBeardTheStyleAsksFor) {
    const std::vector<HairRoot> roots = m_follicles->roots(HairGroup::BEARD, m_body);
    const std::vector<bool> bare(m_body.m_surface.m_positions.size(), false);
    const auto count = [&](BeardStyle style, float gender) {
        return growShortHair(HairGroup::BEARD, roots, m_skin, {.m_gender = gender, .m_beardStyle = style}, 1.0f, bare)
            .count();
    };

    EXPECT_EQ(count(BeardStyle::SHAVEN, 0.0f), 0u);
    EXPECT_GT(count(BeardStyle::MOUSTACHE, 0.0f), 0u);
    EXPECT_GT(count(BeardStyle::FULL, 0.0f), count(BeardStyle::MOUSTACHE, 0.0f));
}

TEST_F(HairGroomTest, GrowsNoBodyHairUnderClothes) {
    const std::vector<HairRoot> roots = m_follicles->roots(HairGroup::BODY, m_body);
    const std::size_t size = m_body.m_surface.m_positions.size();
    const CharacterRecipe recipe{.m_bodyHair = 1.0f};

    EXPECT_GT(growShortHair(HairGroup::BODY, roots, {}, recipe, 1.0f, std::vector<bool>(size, false)).count(), 0u);
    EXPECT_EQ(growShortHair(HairGroup::BODY, roots, {}, recipe, 1.0f, std::vector<bool>(size, true)).count(), 0u);
}

}  // namespace
}  // namespace MakersDozen::Creator
