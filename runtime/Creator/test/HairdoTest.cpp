#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/HairShade.h"
#include "MakersDozen/Creator/Hairdo.h"
#include "MakersDozen/Creator/HeadSpace.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr float CLOTHING = 0.018f;

class HairdoTest : public ::testing::Test {
protected:
    void SetUp() override {
        const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("hair/head.mdca"));
        ASSERT_NE(file, nullptr);
        m_head = HeadSpace::create(*file, Testing::bodySpace().surface().surfaceSize());
        ASSERT_NE(m_head, nullptr);
        m_head->fit(m_body, 1.0f, CLOTHING);
    }

    [[nodiscard]] WornHair wear(const CharacterRecipe& recipe, float detail = 1.0f) const {
        const std::unique_ptr<ArrayFile> file =
            ArrayFile::create(Testing::readData("hair/" + std::string(hairFile(recipe.m_hairStyle)) + ".mdca"));
        const std::unique_ptr<Hairdo> hairdo = Hairdo::create(*file, recipe.m_hairStyle, m_roots.size());
        return hairdo == nullptr ? WornHair{} : hairdo->wear(*m_head, m_roots, recipe, detail);
    }

    /// The height under which a tenth of the strands end.
    [[nodiscard]] static float lowTips(const WornHair& hair) {
        std::vector<float> tips;
        for (std::size_t index = 0; index < hair.m_strands.count(); ++index) {
            tips.push_back(hair.m_strands.strand(index).back().y);
        }
        std::ranges::sort(tips);
        return tips[tips.size() / 10];
    }

    const BodyShape m_body = Testing::bodySpace().shape({});
    const std::unique_ptr<Follicles> m_follicles =
        Follicles::create(Testing::bodyFile(), Testing::bodySpace().surface().surfaceSize());
    const std::vector<HairRoot> m_roots = m_follicles->roots(HairGroup::SCALP, m_body);
    std::unique_ptr<HeadSpace> m_head;
};

TEST_F(HairdoTest, GrowsEveryStyleFromTheScalpAndOutOfTheSkin) {
    for (std::uint32_t style = 1; style < static_cast<std::uint32_t>(HairStyle::COUNT); ++style) {
        const WornHair hair = wear({.m_hairStyle = static_cast<HairStyle>(style)});
        ASSERT_GT(hair.m_strands.count(), 1000u) << style;
        std::size_t under = 0;
        for (std::size_t index = 0; index < hair.m_strands.count(); ++index) {
            const std::span<const Vec3> strand = hair.m_strands.strand(index);
            ASSERT_LT(length(strand.front() - m_roots[hair.m_strands.m_roots[index]].m_position), 1.0e-4f);
            under += static_cast<std::size_t>(std::ranges::count_if(
                strand.subspan(1), [&](const Vec3& point) { return m_head->at(point).m_distance < -0.003f; }));
        }
        EXPECT_LT(static_cast<float>(under), 0.01f * static_cast<float>(hair.m_strands.m_points.size())) << style;
    }
}

TEST_F(HairdoTest, GrowsLongerHairLower) {
    const float shorter = lowTips(wear({.m_hairStyle = HairStyle::LONG, .m_hairLength = 0.0f}));
    const float longer = lowTips(wear({.m_hairStyle = HairStyle::LONG, .m_hairLength = 1.0f}));

    EXPECT_LT(longer, shorter - 0.10f);
}

TEST_F(HairdoTest, OnlyLetsLongHairSwing) {
    const WornHair longHair = wear({.m_hairStyle = HairStyle::LONG});

    ASSERT_FALSE(longHair.m_guides.m_points.empty());
    ASSERT_EQ(longHair.m_holds.size(), longHair.m_strands.count());
    const std::size_t guides = longHair.m_guides.m_points.size() / longHair.m_guides.m_perGuide;
    for (const GuideHold& hold : longHair.m_holds) {
        ASSERT_LT(hold.m_guides[0], guides);
        ASSERT_LT(hold.m_guides[1], guides);
        ASSERT_GE(hold.m_share, 0.49f);
    }
    EXPECT_TRUE(wear({.m_hairStyle = HairStyle::BUZZ}).m_guides.m_points.empty());
}

TEST_F(HairdoTest, GrowsShortFineHairAlongTheEdge) {
    const WornHair hair = wear({.m_hairStyle = HairStyle::PONYTAIL});

    ASSERT_GT(hair.m_fringe.count(), 1000u);
    EXPECT_LT(hair.m_fringe.m_width, hair.m_strands.m_width);
    std::size_t apart = 0;
    for (std::size_t index = 0; index < hair.m_fringe.count(); ++index) {
        const std::span<const Vec3> strand = hair.m_fringe.strand(index);
        ASSERT_LT(length(strand.front() - m_roots[hair.m_fringe.m_roots[index]].m_position), 0.006f);
        ASSERT_LT(length(strand.back() - strand.front()), 0.045f);
        apart += std::abs(m_head->at(strand.back()).m_distance) > 0.006f ? 1u : 0u;
    }
    EXPECT_LT(static_cast<float>(apart), 0.05f * static_cast<float>(hair.m_fringe.count()));
    EXPECT_EQ(wear({.m_hairStyle = HairStyle::BUZZ}).m_fringe.count(), 0u);
}

TEST_F(HairdoTest, TellsHowDeepBehindTheEdgeStrandsGrow) {
    const WornHair hair = wear({.m_hairStyle = HairStyle::LONG});

    ASSERT_EQ(hair.m_depths.size(), hair.m_strands.count());
    EXPECT_LT(std::ranges::min(hair.m_depths), 0.002f);
    EXPECT_GT(std::ranges::max(hair.m_depths), 0.025f);
}

TEST_F(HairdoTest, SwingsATiedTailFromWhereItIsTied) {
    const WornHair hair = wear({.m_hairStyle = HairStyle::PONYTAIL});

    ASSERT_FALSE(hair.m_holds.empty());
    for (const GuideHold& hold : hair.m_holds) {
        ASSERT_GT(hold.m_from, 0.0f);
    }
}

TEST_F(HairdoTest, ThinsWithDensityAndRecession) {
    const std::size_t full = wear({.m_hairStyle = HairStyle::CROP, .m_hairDensity = 1.0f}).m_strands.count();
    const WornHair receding = wear({.m_hairStyle = HairStyle::CROP, .m_recession = 0.6f});

    EXPECT_LT(wear({.m_hairStyle = HairStyle::CROP, .m_hairDensity = 0.2f}).m_strands.count(), full);
    for (const std::uint32_t root : receding.m_strands.m_roots) {
        ASSERT_GE(m_roots[root].m_threshold, 0.6f);
    }
}

TEST_F(HairdoTest, GivesStrandsFewerPointsForLessDetail) {
    const WornHair full = wear({.m_hairStyle = HairStyle::LONG});
    const WornHair less = wear({.m_hairStyle = HairStyle::LONG}, 0.5f);

    EXPECT_EQ(less.m_strands.count(), full.m_strands.count());
    EXPECT_NEAR(
        static_cast<float>(less.m_strands.strand(0).size()),
        0.5f * static_cast<float>(full.m_strands.strand(0).size()),
        1.0f);
}

TEST_F(HairdoTest, ShadesWhatLiesUnderTheHair) {
    const HairShade shade(wear({.m_hairStyle = HairStyle::LONG}).m_strands);
    const Vec3 above{0.0f, m_body.m_height + 0.10f, 0.0f};
    float seen = 0.0f;
    for (const HairRoot& root : m_roots) {
        seen += shade.seen(root.m_position, root.m_normal) / static_cast<float>(m_roots.size());
    }

    EXPECT_LT(seen, 0.6f);
    EXPECT_FLOAT_EQ(shade.seen(above, {0.0f, 1.0f, 0.0f}), 1.0f);
    EXPECT_FLOAT_EQ(HairShade{}.seen(m_roots.front().m_position, m_roots.front().m_normal), 1.0f);
}

TEST_F(HairdoTest, RefusesAFileWithoutStrands) {
    EXPECT_EQ(Hairdo::create(Testing::bodyFile(), HairStyle::LONG, m_roots.size()), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
