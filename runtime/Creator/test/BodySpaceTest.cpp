#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/BodySpace.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr float MILLIMETRE = 0.001f;

struct Extent {
    float m_least = 0.0f;
    float m_most = 0.0f;
};

[[nodiscard]] Extent standing(const BodyShape& body) {
    const auto [least, most] = std::ranges::minmax_element(body.m_surface.m_positions, {}, &Vec3::y);
    return {least->y, most->y};
}

/// How far the trunk reaches from front to back at a height, in metres.
[[nodiscard]] float depthAt(const BodyShape& body, float height) {
    float least = 1.0f;
    float most = -1.0f;
    for (const Vec3& point : body.m_surface.m_positions) {
        if (std::abs(point.y - height) < 0.015f && std::abs(point.x) < 0.10f) {
            least = std::min(least, point.z);
            most = std::max(most, point.z);
        }
    }
    return most - least;
}

TEST(BodySpaceTest, IsAsTallAsTheRecipeAsks) {
    for (const float gender : {0.0f, 1.0f}) {
        for (const float height : {145.0f, 178.0f, 205.0f}) {
            const BodyShape body =
                Testing::bodySpace().shape({.m_gender = gender, .m_ageYears = 40.0f, .m_heightCentimetres = height});
            const Extent extent = standing(body);

            EXPECT_NEAR(extent.m_most - extent.m_least, height * 0.01f, 6.0f * MILLIMETRE);
            EXPECT_NEAR(body.m_height, height * 0.01f, 6.0f * MILLIMETRE);
        }
    }
}

TEST(BodySpaceTest, StandsOnTheGround) {
    EXPECT_NEAR(standing(Testing::bodySpace().shape({.m_heightCentimetres = 150.0f})).m_least, 0.0f, 4.0f * MILLIMETRE);
    EXPECT_NEAR(standing(Testing::bodySpace().shape({.m_heightCentimetres = 200.0f})).m_least, 0.0f, 4.0f * MILLIMETRE);
}

TEST(BodySpaceTest, GetsDeeperWithWeight) {
    const BodyShape slim = Testing::bodySpace().shape({.m_weight = 0.0f});
    const BodyShape heavy = Testing::bodySpace().shape({.m_weight = 1.0f});

    EXPECT_GT(depthAt(heavy, 1.1f), depthAt(slim, 1.1f) + 0.05f);
}

TEST(BodySpaceTest, KeepsTheBodyWhenTheNoseChanges) {
    const BodyShape before = Testing::bodySpace().shape({});
    const BodyShape after = Testing::bodySpace().shape({.m_noseWidth = 1.0f});
    float inFace = 0.0f;
    float below = 0.0f;
    for (std::size_t at = 0; at < before.m_surface.m_positions.size(); ++at) {
        const float moved = length(after.m_surface.m_positions[at] - before.m_surface.m_positions[at]);
        float& most = before.m_surface.m_positions[at].y > 1.5f ? inFace : below;
        most = std::max(most, moved);
    }

    EXPECT_GT(inFace, 2.0f * MILLIMETRE);
    EXPECT_LT(below, 0.1f * MILLIMETRE);
}

TEST(BodySpaceTest, PutsTheEyesInTheHeadLeftThenRight) {
    const BodyShape body = Testing::bodySpace().shape({});

    EXPECT_GT(body.m_eyes[0].m_centre.x, 0.02f);
    EXPECT_LT(body.m_eyes[1].m_centre.x, -0.02f);
    for (const EyeShape& eye : body.m_eyes) {
        EXPECT_NEAR(eye.m_radius, 0.013f, 0.003f);
        EXPECT_GT(eye.m_centre.y, body.m_height * 0.9f);
        EXPECT_GT(eye.m_blinkAngle, 0.1f);
    }
}

TEST(BodySpaceTest, ListsParentsBeforeTheirChildren) {
    const std::span<const std::int16_t> parents = Testing::bodySpace().jointParents();

    ASSERT_EQ(parents.size(), Testing::bodySpace().jointCount());
    for (std::size_t joint = 0; joint < parents.size(); ++joint) {
        EXPECT_LT(parents[joint], static_cast<int>(joint));
    }
}

TEST(BodySpaceTest, FindsJointsByName) {
    EXPECT_TRUE(Testing::bodySpace().findJoint("foot.L").has_value());
    EXPECT_FALSE(Testing::bodySpace().findJoint("tail").has_value());
}

TEST(BodySpaceTest, RefusesAFileWithoutABody) {
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("motion.mdca"));
    ASSERT_NE(file, nullptr);

    EXPECT_EQ(BodySpace::create(*file), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
