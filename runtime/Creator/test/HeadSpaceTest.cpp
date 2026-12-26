#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/HeadSpace.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr float EYE_RADIUS = 0.0128f;

class HeadSpaceTest : public ::testing::Test {
protected:
    void SetUp() override {
        const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("hair/head.mdca"));
        ASSERT_NE(file, nullptr);
        m_head = HeadSpace::create(*file, Testing::bodySpace().surface().surfaceSize());
        ASSERT_NE(m_head, nullptr);
    }

    /// Fits the space to the body of `recipe`, with clothes `clothing` metres off its skin.
    BodyShape fit(const CharacterRecipe& recipe, float clothing) {
        BodyShape body = Testing::bodySpace().shape(recipe);
        m_head->fit(body, body.m_eyes[0].m_radius / EYE_RADIUS, clothing);
        return body;
    }

    std::unique_ptr<HeadSpace> m_head;
};

TEST_F(HeadSpaceTest, TakesPlacesToTheBodyAndBack) {
    fit({.m_gender = 1.0f, .m_ageYears = 70.0f, .m_heightCentimetres = 158.0f, .m_african = 1.0f}, 0.01f);

    for (const Vec3 place : {Vec3{0.0f, 0.10f, -0.05f}, Vec3{0.08f, 0.02f, -0.02f}, Vec3{-0.10f, -0.30f, -0.27f}}) {
        EXPECT_LT(length(m_head->onTemplate(m_head->fitted(place)) - place), 0.001f);
    }
}

TEST_F(HeadSpaceTest, FindsTheSkinOfEveryHeadWhereItIs) {
    const std::unique_ptr<Follicles> follicles =
        Follicles::create(Testing::bodyFile(), Testing::bodySpace().surface().surfaceSize());
    for (const CharacterRecipe& recipe :
         {CharacterRecipe{},
          CharacterRecipe{.m_gender = 1.0f, .m_heightCentimetres = 156.0f, .m_weight = 0.9f, .m_asian = 1.0f},
          CharacterRecipe{.m_ageYears = 82.0f, .m_heightCentimetres = 196.0f, .m_african = 1.0f}}) {
        const BodyShape body = fit(recipe, 0.0f);
        std::vector<float> errors;
        for (const HairRoot& root : follicles->roots(HairGroup::SCALP, body)) {
            errors.push_back(std::abs(m_head->at(root.m_position + root.m_normal * 0.01f).m_distance - 0.01f));
        }
        std::ranges::sort(errors);
        EXPECT_LT(errors[errors.size() / 2], 0.0015f);
        EXPECT_LT(errors[errors.size() * 95 / 100], 0.004f);
    }
}

TEST_F(HeadSpaceTest, KnowsNothingFarFromTheHead) {
    const BodyShape body = fit({.m_gender = 1.0f, .m_heightCentimetres = 150.0f}, 0.0f);

    EXPECT_EQ(m_head->at(body.m_eyes[0].m_centre + Vec3{0.0f, 2.0f, 0.0f}).m_distance, FAR_AWAY);
}

TEST_F(HeadSpaceTest, MovesHairOutWithTheClothesBelowTheNeck) {
    const Vec3 crown{0.0f, 0.11f, -0.08f};
    const Vec3 back{0.0f, -0.35f, -0.20f};
    fit({}, 0.0f);
    const Vec3 bareCrown = m_head->fitted(crown);
    const Vec3 bareBack = m_head->fitted(back);

    fit({}, 0.03f);

    EXPECT_LT(length(m_head->fitted(crown) - bareCrown), 1.0e-4f);
    EXPECT_GT(length(m_head->fitted(back) - bareBack), 0.015f);
}

TEST_F(HeadSpaceTest, RefusesAFileWithoutTheGrid) {
    EXPECT_EQ(HeadSpace::create(Testing::bodyFile(), Testing::bodySpace().surface().surfaceSize()), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
