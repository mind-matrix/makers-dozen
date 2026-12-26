#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <vector>

#include "MakersDozen/Creator/DistanceField.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr float RADIUS = 0.1f;
constexpr float SPACING = 0.008f;
constexpr int POINTS = 6000;

/// Points spread evenly over a ball around the origin; their directions are the ball's normals.
[[nodiscard]] std::vector<Vec3> directions() {
    std::vector<Vec3> out;
    for (int at = 0; at < POINTS; ++at) {
        const float y = 1.0f - 2.0f * (static_cast<float>(at) + 0.5f) / static_cast<float>(POINTS);
        const float around = static_cast<float>(at) * std::numbers::pi_v<float> * (3.0f - std::sqrt(5.0f));
        const float wide = std::sqrt(1.0f - y * y);
        out.push_back({wide * std::cos(around), y, wide * std::sin(around)});
    }
    return out;
}

[[nodiscard]] DistanceField ball(bool kept) {
    const std::vector<Vec3> normals = directions();
    std::vector<Vec3> positions;
    for (const Vec3& normal : normals) {
        positions.push_back(normal * RADIUS);
    }
    return {
        positions,
        normals,
        std::vector<bool>(positions.size(), kept),
        Vec3{-0.16f, -0.16f, -0.16f},
        Vec3{0.16f, 0.16f, 0.16f},
        SPACING};
}

TEST(DistanceFieldTest, MeasuresHowFarPointsAreFromTheSurface) {
    const DistanceField field = ball(true);

    for (const float away : {-0.03f, -0.01f, 0.0f, 0.01f, 0.04f}) {
        const Vec3 way = normalize(Vec3{0.3f, 0.8f, -0.4f});
        EXPECT_NEAR(field.at(way * (RADIUS + away)).m_distance, away, 0.003f);
    }
}

TEST(DistanceFieldTest, PointsOutOfTheSurface) {
    const DistanceField field = ball(true);
    const Vec3 way = normalize(Vec3{-0.5f, 0.2f, 0.7f});

    EXPECT_GT(dot(field.at(way * (RADIUS + 0.01f)).m_outward, way), 0.95f);
    EXPECT_GT(dot(field.at(way * (RADIUS - 0.01f)).m_outward, way), 0.95f);
}

TEST(DistanceFieldTest, KnowsItsSideWhereSomeNormalsMislead) {
    std::vector<Vec3> normals = directions();
    std::vector<Vec3> positions;
    for (Vec3& normal : normals) {
        positions.push_back(normal * RADIUS);
        if (normal.x > 0.97f) {
            normal = normal * -1.0f;
        }
    }

    const DistanceField field(
        positions,
        normals,
        std::vector<bool>(positions.size(), true),
        {-0.16f, -0.16f, -0.16f},
        {0.16f, 0.16f, 0.16f},
        SPACING);

    EXPECT_NEAR(field.at({RADIUS + 0.03f, 0.0f, 0.0f}).m_distance, 0.03f, 0.003f);
    EXPECT_NEAR(field.at({RADIUS - 0.03f, 0.0f, 0.0f}).m_distance, -0.03f, 0.003f);
}

TEST(DistanceFieldTest, IsFarAwayOutsideOfItsBox) {
    EXPECT_FLOAT_EQ(ball(true).at({0.5f, 0.0f, 0.0f}).m_distance, FAR_AWAY);
    EXPECT_FLOAT_EQ(DistanceField{}.at({}).m_distance, FAR_AWAY);
}

TEST(DistanceFieldTest, LeavesOutWhatIsNotKept) {
    EXPECT_FLOAT_EQ(ball(false).at({RADIUS, 0.0f, 0.0f}).m_distance, FAR_AWAY);
}

}  // namespace
}  // namespace MakersDozen::Creator
