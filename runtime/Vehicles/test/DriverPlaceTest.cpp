#include "MakersDozen/Vehicles/DriverPlace.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>

#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleShape.h"
#include "SampleRecipes.h"

namespace MakersDozen::Vehicles {
namespace {

using Junk::Core::Vec3;
using TestSupport::SampleRecipe;
using TestSupport::usual;

float distanceToSegment(const Vec3& point, const Vec3& from, const Vec3& to) {
    const Vec3 way = to - from;
    const float share = std::clamp(dot(point - from, way) / std::max(dot(way, way), 1.0e-12f), 0.0f, 1.0f);
    return length(point - (from + way * share));
}

float distanceToTriangle(const Vec3& point, const Vec3& a, const Vec3& b, const Vec3& c) {
    const Vec3 normal = cross(b - a, c - a);
    const float area = dot(normal, normal);
    const auto isInside = [&](const Vec3& from, const Vec3& to) {
        return dot(cross(to - from, point - from), normal) >= 0.0f;
    };
    if (area > 1.0e-14f && isInside(a, b) && isInside(b, c) && isInside(c, a)) {
        return std::abs(dot(point - a, normal)) / std::sqrt(area);
    }
    return std::min({distanceToSegment(point, a, b), distanceToSegment(point, b, c), distanceToSegment(point, c, a)});
}

/// How far the surface of `part` of `shape` is from `point`.
float distanceTo(const VehicleShape& shape, Part part, const Vec3& point) {
    float nearest = std::numeric_limits<float>::max();
    const ShapePart& pieces = shape[part];
    for (const ShapeMesh* mesh : {&pieces.m_solid, &pieces.m_glass}) {
        const auto at = [&](std::size_t index) { return mesh->m_vertices[mesh->m_indices[index]].m_position; };
        for (std::size_t first = 0; first < mesh->m_indices.size(); first += 3) {
            nearest = std::min(nearest, distanceToTriangle(point, at(first), at(first + 1), at(first + 2)));
        }
    }
    return nearest;
}

class DriverPlaceTest : public testing::TestWithParam<SampleRecipe> {
protected:
    DriverPlaceTest() : m_place(driverPlaceOf(GetParam().m_recipe)), m_shape(shapeOf(GetParam().m_recipe, 0)) {
    }

    DriverPlace m_place;
    VehicleShape m_shape;
};

TEST_P(DriverPlaceTest, HasTheHandsOnTheControls) {
    constexpr float NEAR = 0.012f;
    for (std::size_t hand = 0; hand < m_place.m_hands.size(); ++hand) {
        const HandHold& hold = m_place.m_hands[hand];
        EXPECT_NEAR(length(hold.m_out), 1.0f, 1.0e-3f) << hand;
        EXPECT_NEAR(length(hold.m_fingers), 1.0f, 1.0e-3f) << hand;
        EXPECT_NEAR(dot(hold.m_out, hold.m_fingers), 0.0f, 1.0e-3f) << hand;
        if (m_place.m_isSeen && !hold.m_isFlat) {
            EXPECT_LT(distanceTo(m_shape, hold.m_part, hold.m_place), hold.m_radius + NEAR) << hand;
        }
    }
}

TEST_P(DriverPlaceTest, HasTheFeetOnSomething) {
    constexpr float NEAR = 0.1f;
    for (std::size_t foot = 0; m_place.m_isSeen && foot < m_place.m_feet.size(); ++foot) {
        const FootHold& hold = m_place.m_feet[foot];
        EXPECT_LT(distanceTo(m_shape, hold.m_part, hold.m_place), NEAR) << foot;
    }
}

TEST_P(DriverPlaceTest, HasAHandleOnItsDoor) {
    if (m_place.m_wayIn != WayIn::DOOR) {
        GTEST_SKIP();
    }
    constexpr float NEAR = 0.03f;
    const Vec3 hinge = rigOf(GetParam().m_recipe)[m_place.m_door].m_pivot;
    EXPECT_LT(distanceTo(m_shape, m_place.m_door, m_place.m_handle), NEAR);
    EXPECT_LT(m_place.m_handle.z, hinge.z - 0.4f);
    EXPECT_GT(m_place.m_handle.x * m_place.m_side, 0.4f);
    EXPECT_GT(m_place.m_doorTop, m_place.m_hips.y + 0.5f);
}

TEST_P(DriverPlaceTest, IsInTheReachOfSomeone) {
    if (!m_place.m_isSeen) {
        GTEST_SKIP();
    }
    const float facing = m_place.m_heading;
    const Vec3 ahead{std::sin(facing), 0.0f, std::cos(facing)};
    for (const FootHold& hold : m_place.m_feet) {
        EXPECT_LT(length(hold.m_place - m_place.m_hips), 1.05f);
        EXPECT_LT(hold.m_place.y, m_place.m_hips.y + 0.35f);
    }
    for (const HandHold& hold : m_place.m_hands) {
        const Vec3 shoulders = m_place.m_hips + Vec3{0.0f, 0.45f, 0.0f};
        EXPECT_LT(length(hold.m_place - shoulders), 1.0f);
        EXPECT_GT(dot(hold.m_place - m_place.m_hips, ahead), -0.05f);
    }
    const Vec3 left = cross(Vec3{0.0f, 1.0f, 0.0f}, ahead);
    EXPECT_GT(dot(m_place.m_hands[0].m_place - m_place.m_hands[1].m_place, left), 0.0f);
}

INSTANTIATE_TEST_SUITE_P(
    EveryStyle,
    DriverPlaceTest,
    testing::ValuesIn(TestSupport::everyStyle()),
    TestSupport::nameOf);

TEST(DriverPlaceStyleTest, IsAtTheSideThatTheCarSteersFrom) {
    VehicleRecipe recipe = usual(BodyStyle::SALOON);
    const DriverPlace left = driverPlaceOf(recipe);
    recipe.m_steersFromRight = true;
    const DriverPlace right = driverPlaceOf(recipe);

    EXPECT_EQ(left.m_door, Part::DOOR_FRONT_LEFT);
    EXPECT_EQ(right.m_door, Part::DOOR_FRONT_RIGHT);
    EXPECT_GT(left.m_handle.x, 0.0f);
    EXPECT_LT(right.m_handle.x, 0.0f);
    EXPECT_GT(left.m_hips.x, 0.0f);
    EXPECT_LT(right.m_hips.x, 0.0f);
}

}  // namespace
}  // namespace MakersDozen::Vehicles
