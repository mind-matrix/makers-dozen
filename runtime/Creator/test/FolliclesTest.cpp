#include <gtest/gtest.h>

#include <algorithm>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Follicles.h"

namespace MakersDozen::Creator {
namespace {

class FolliclesTest : public ::testing::Test {
protected:
    const BodyShape m_body = Testing::bodySpace().shape({});
    const std::unique_ptr<Follicles> m_follicles =
        Follicles::create(Testing::bodyFile(), Testing::bodySpace().surface().surfaceSize());
};

TEST_F(FolliclesTest, GrowHairOutOfTheSkin) {
    ASSERT_NE(m_follicles, nullptr);
    for (const HairGroup group :
         {HairGroup::SCALP, HairGroup::BROW, HairGroup::LASH, HairGroup::BEARD, HairGroup::BODY}) {
        const std::vector<HairRoot> roots = m_follicles->roots(group, m_body);
        ASSERT_FALSE(roots.empty());
        for (const HairRoot& root : roots) {
            ASSERT_LT(length(root.m_position - m_body.m_surface.m_positions[root.m_vertex]), 0.03f);
            ASSERT_NEAR(length(root.m_direction), 1.0f, 1.0e-3f);
        }
    }
}

TEST_F(FolliclesTest, PutTheScalpAboveTheBeard) {
    ASSERT_NE(m_follicles, nullptr);
    const auto middle = [&](HairGroup group) {
        float sum = 0.0f;
        const std::vector<HairRoot> roots = m_follicles->roots(group, m_body);
        for (const HairRoot& root : roots) {
            sum += root.m_position.y;
        }
        return sum / static_cast<float>(roots.size());
    };

    EXPECT_GT(middle(HairGroup::SCALP), middle(HairGroup::BROW));
    EXPECT_GT(middle(HairGroup::BROW), middle(HairGroup::BEARD));
}

TEST_F(FolliclesTest, FindTheSameRootsInTheTexture) {
    ASSERT_NE(m_follicles, nullptr);
    const std::vector<HairPlace> places = m_follicles->places(HairGroup::BEARD, Testing::bodySpace().surface(), m_body);

    ASSERT_EQ(places.size(), m_follicles->roots(HairGroup::BEARD, m_body).size());
    EXPECT_TRUE(std::ranges::all_of(places, [](const HairPlace& place) {
        return place.m_uv.x >= 0.0f && place.m_uv.x <= 1.0f && place.m_uv.y >= 0.0f && place.m_uv.y <= 1.0f;
    }));
}

TEST_F(FolliclesTest, PutEachLashOnTheTextureOfALid) {
    ASSERT_NE(m_follicles, nullptr);
    const std::vector<HairPlace> places = m_follicles->places(HairGroup::LASH, Testing::bodySpace().surface(), m_body);

    ASSERT_FALSE(places.empty());
    EXPECT_TRUE(std::ranges::all_of(places, [](const HairPlace& place) {
        return place.m_uv.x > 0.80f && place.m_uv.x < 0.87f && place.m_uv.y > 0.45f && place.m_uv.y < 0.58f;
    }));
}

TEST_F(FolliclesTest, RefuseAFileWithoutHair) {
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("motion.mdca"));
    ASSERT_NE(file, nullptr);

    EXPECT_EQ(Follicles::create(*file, 100), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
