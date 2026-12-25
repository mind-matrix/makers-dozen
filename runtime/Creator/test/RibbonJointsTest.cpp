#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/Hairdo.h"
#include "MakersDozen/Creator/HeadSpace.h"
#include "MakersDozen/Creator/RibbonJoints.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr float CLOTHING = 0.018f;
constexpr float SCALP_REACH = 0.02f;

/// Strands of `points` points that run straight down, the first `bent` of them over a quarter of a circle.
[[nodiscard]] Strands hooks(std::size_t points, std::size_t bent) {
    Strands strands;
    for (std::size_t strand = 0; strand < 100; ++strand) {
        Vec3 place{0.0f, 0.0f, 0.001f * static_cast<float>(strand)};
        for (std::size_t point = 0; point < points; ++point) {
            strands.m_points.push_back(place);
            const float turned = std::min(static_cast<float>(point) / static_cast<float>(bent), 1.0f) * 1.5708f;
            place = place + Vec3{std::cos(turned), -std::sin(turned), 0.0f} * 0.02f;
        }
        strands.m_starts.push_back(static_cast<std::uint32_t>(strands.m_points.size()));
        strands.m_roots.push_back(0);
    }
    return strands;
}

TEST(RibbonJointsTest, StartsAndEndsWithTheStrand) {
    for (const std::vector<std::uint32_t>& joints : ribbonJoints(hooks(21, 8))) {
        EXPECT_EQ(joints.front(), 0u);
        EXPECT_EQ(joints.back(), 40u);
        EXPECT_TRUE(std::ranges::is_sorted(joints));
    }
}

TEST(RibbonJointsTest, PutsPiecesWhereHairBends) {
    const RibbonJoints joints = ribbonJoints(hooks(21, 8));

    EXPECT_EQ(joints.front().size(), 41u);
    EXPECT_LT(joints.back().size(), 12u);
    EXPECT_LT(joints.back()[1] - joints.back()[0], 8u);
    EXPECT_GT(joints.back().back() - joints.back()[joints.back().size() - 2], 16u);
}

TEST(RibbonJointsTest, KeepsEveryStyleAboveTheScalp) {
    const std::unique_ptr<ArrayFile> headFile = ArrayFile::create(Testing::readData("hair/head.mdca"));
    ASSERT_NE(headFile, nullptr);
    const std::size_t vertices = Testing::bodySpace().surface().surfaceSize();
    const std::unique_ptr<HeadSpace> head = HeadSpace::create(*headFile, vertices);
    ASSERT_NE(head, nullptr);
    const BodyShape body = Testing::bodySpace().shape({});
    head->fit(body, 1.0f, CLOTHING);
    const std::vector<HairRoot> roots = Follicles::create(Testing::bodyFile(), vertices)->roots(HairGroup::SCALP, body);
    for (std::uint32_t style = 1; style < static_cast<std::uint32_t>(HairStyle::COUNT); ++style) {
        const CharacterRecipe recipe{.m_hairStyle = static_cast<HairStyle>(style)};
        const std::unique_ptr<ArrayFile> file =
            ArrayFile::create(Testing::readData("hair/" + std::string(hairFile(recipe.m_hairStyle)) + ".mdca"));
        const std::unique_ptr<Hairdo> hairdo = Hairdo::create(*file, recipe.m_hairStyle, roots.size());
        ASSERT_NE(hairdo, nullptr);
        const Strands strands = hairdo->wear(*head, roots, recipe, 0.65f).m_strands;
        const std::vector<std::uint32_t> joints = ribbonJoints(strands).back();
        std::size_t near = 0;
        std::size_t under = 0;
        for (std::size_t index = 0; index < strands.count(); index += 7) {
            for (std::size_t piece = 1; piece < joints.size(); ++piece) {
                const Vec3 from = onCurve(strands.strand(index), static_cast<float>(joints[piece - 1]) * 0.5f);
                const Vec3 to = onCurve(strands.strand(index), static_cast<float>(joints[piece]) * 0.5f);
                const float above = head->at((from + to) * 0.5f).m_distance;
                near += above < SCALP_REACH ? 1 : 0;
                under += above < -0.0015f ? 1 : 0;
            }
        }
        EXPECT_LT(static_cast<float>(under), 0.03f * static_cast<float>(near) + 1.0f) << "style " << style;
    }
}

}  // namespace
}  // namespace MakersDozen::Creator
