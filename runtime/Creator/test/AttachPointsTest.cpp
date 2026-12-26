#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "ArrayFileBuilder.h"
#include "CreatorTestData.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/AttachPoints.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

AttachPoint pointOf(std::size_t index) {
    return static_cast<AttachPoint>(index);
}

std::vector<Transform> atRest(const BodyShape& body) {
    std::vector<Transform> globals;
    for (const Vec3& joint : body.m_joints) {
        globals.push_back({.translation = joint});
    }
    return globals;
}

float distanceTo(std::span<const Vec3> skin, const Vec3& point) {
    float nearest = 10.0f;
    for (const Vec3& position : skin) {
        nearest = std::min(nearest, length(position - point));
    }
    return nearest;
}

class AttachPointsTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_NE(m_points, nullptr);
    }

    const std::unique_ptr<ArrayFile> m_file = ArrayFile::create(Testing::readData("holds.mdca"));
    const std::unique_ptr<AttachPoints> m_points = AttachPoints::create(*m_file, Testing::bodySpace());
};

TEST_F(AttachPointsTest, FindsEveryPointByItsName) {
    for (std::size_t index = 0; index < ATTACH_POINT_COUNT; ++index) {
        EXPECT_EQ(findAttachPoint(attachPointName(pointOf(index))), pointOf(index));
    }
    EXPECT_EQ(attachPointName(AttachPoint::LEFT_HIP), "left-hip");
    EXPECT_FALSE(findAttachPoint("tail").has_value());
}

TEST_F(AttachPointsTest, LiesOnTheSkinOfEveryBody) {
    CharacterRecipe slight;
    slight.m_heightCentimetres = 150.0f;
    slight.m_weight = 0.1f;
    CharacterRecipe broad;
    broad.m_heightCentimetres = 200.0f;
    broad.m_weight = 0.95f;
    broad.m_muscle = 0.9f;
    for (const CharacterRecipe& recipe : {CharacterRecipe{}, slight, broad}) {
        const BodyShape body = Testing::bodySpace().shape(recipe);
        m_points->fit(body, {});
        for (std::size_t index = 0; index < ATTACH_POINT_COUNT; ++index) {
            const Vec3 place = m_points->at(pointOf(index), atRest(body)).translation;
            EXPECT_LT(distanceTo(body.m_surface.m_positions, place), 0.025f)
                << attachPointName(pointOf(index)) << " at " << recipe.m_heightCentimetres;
        }
    }
}

TEST_F(AttachPointsTest, PointsAwayFromTheBody) {
    const BodyShape body = Testing::bodySpace().shape({});
    m_points->fit(body, {});
    for (std::size_t index = 0; index < ATTACH_POINT_COUNT; ++index) {
        const Transform place = m_points->at(pointOf(index), atRest(body));
        const Vec3 outside = transformPoint(place, {0.0f, 0.0f, 0.06f});
        EXPECT_GT(distanceTo(body.m_surface.m_positions, outside), 0.035f) << attachPointName(pointOf(index));
    }
}

TEST_F(AttachPointsTest, MovesOutWithThickClothes) {
    constexpr float THICKNESS = 0.02f;
    const BodyShape body = Testing::bodySpace().shape({});
    m_points->fit(body, {});
    const float bare = m_points->at(AttachPoint::CHEST, atRest(body)).translation.z;
    WornCloth coat{.m_influences = Testing::bodySpace().surface().influences()};
    for (std::size_t index = 0; index < body.m_surface.m_positions.size(); ++index) {
        coat.m_positions.push_back(body.m_surface.m_positions[index] + body.m_surface.m_normals[index] * THICKNESS);
    }

    m_points->fit(body, std::span(&coat, 1));

    EXPECT_NEAR(m_points->at(AttachPoint::CHEST, atRest(body)).translation.z, bare + THICKNESS, 0.006f);
}

TEST_F(AttachPointsTest, GoesAlongWithItsJoint) {
    const BodyShape body = Testing::bodySpace().shape({});
    m_points->fit(body, {});
    std::vector<Transform> globals = atRest(body);
    const std::size_t joint = m_points->joint(AttachPoint::LEFT_WRIST);
    const Vec3 before = m_points->at(AttachPoint::LEFT_WRIST, globals).translation - globals[joint].translation;

    globals[joint].rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 3.14159265f);
    const Vec3 after = m_points->at(AttachPoint::LEFT_WRIST, globals).translation - globals[joint].translation;

    EXPECT_NEAR(after.x, -before.x, 1.0e-4f);
    EXPECT_NEAR(after.y, before.y, 1.0e-4f);
    EXPECT_NEAR(after.z, -before.z, 1.0e-4f);
}

TEST_F(AttachPointsTest, RejectsAFileWithoutPoints) {
    const std::unique_ptr<ArrayFile> file = Testing::ArrayFileBuilder().addText("points", "back").build();
    EXPECT_EQ(AttachPoints::create(*file, Testing::bodySpace()), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
