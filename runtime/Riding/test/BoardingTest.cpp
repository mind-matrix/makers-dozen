#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <string>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Riding/Boarding.h"
#include "MakersDozen/Vehicles/DriverPlace.h"
#include "SampleRecipes.h"

namespace MakersDozen::Riding {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Vehicles::BodyStyle;
using Vehicles::DriverPlace;
using Vehicles::WayIn;
using Vehicles::TestSupport::SampleRecipe;

constexpr RiderMeasures BODY{};

BoardingSpot standingAt(const DriverPlace& place) {
    BoardingSpot spot{.m_standing = boardingSpotOf(place, BODY, 0.0f)};
    const Quat turned = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, spot.m_standing.m_heading);
    for (std::size_t side = 0; side < 2; ++side) {
        const Vec3 aside{side == 0 ? 0.10f : -0.10f, 0.0f, 0.12f};
        spot.m_balls[side] = {.translation = spot.m_standing.m_place + rotate(turned, aside), .rotation = turned};
    }
    return spot;
}

class BoardingTest : public ::testing::TestWithParam<SampleRecipe> {
protected:
    const DriverPlace m_place = Vehicles::driverPlaceOf(GetParam().m_recipe);
    const BoardingSpot m_spot = standingAt(m_place);
    const BoardingPlan m_plan = boardingPlanOf(m_place, BODY, m_spot);
};

TEST_P(BoardingTest, StartsBesideTheVehicle) {
    if (m_place.m_wayIn == WayIn::LADDER) {
        GTEST_SKIP() << "sits at once";
    }

    EXPECT_GT(m_spot.m_standing.m_place.x * m_place.m_side, 0.0f);
    EXPECT_NEAR(m_spot.m_standing.m_place.y, 0.0f, 1.0e-4f);
    const Vec3 hips = m_plan.bodyAt(0.0f).m_hips;
    EXPECT_LT(length(Vec3{hips.x, 0.0f, hips.z} - m_spot.m_standing.m_place), 0.12f);
}

TEST_P(BoardingTest, EndsWithTheHipsOnTheSeat) {
    const Vec3 hips = m_plan.bodyAt(m_plan.m_seconds).m_hips;

    EXPECT_NEAR(hips.x, m_place.m_hips.x, 0.12f);
    EXPECT_NEAR(hips.z, m_place.m_hips.z, 0.12f);
}

TEST_P(BoardingTest, ShutsTheDoorItOpens) {
    if (m_place.m_wayIn != WayIn::DOOR || m_place.m_door == Vehicles::Part::BODY) {
        GTEST_SKIP() << "has no door";
    }
    float widest = 0.0f;
    for (float time = 0.0f; time < m_plan.m_seconds; time += 0.05f) {
        widest = std::max(widest, m_plan.doorAt(time));
    }

    EXPECT_FLOAT_EQ(m_plan.doorAt(0.0f), 0.0f);
    EXPECT_GT(widest, 0.6f);
    EXPECT_FLOAT_EQ(m_plan.doorAt(m_plan.m_seconds), 0.0f);
}

TEST_P(BoardingTest, HasEachLimbDoOneThingAfterTheOther) {
    for (const auto& limbs : {m_plan.m_hands, m_plan.m_feet}) {
        for (const auto& touches : limbs) {
            ASSERT_FALSE(touches.empty());
            for (std::size_t next = 1; next < touches.size(); ++next) {
                EXPECT_LE(touches[next - 1].m_arrives, touches[next].m_leaves + 1.0e-4f) << next;
                EXPECT_LE(touches[next].m_leaves, touches[next].m_arrives) << next;
            }
            EXPECT_LE(touches.back().m_arrives, m_plan.m_seconds + 1.0e-4f);
        }
    }
}

TEST_P(BoardingTest, NeverHasBothFeetInTheAirWhileStanding) {
    if (m_place.m_wayIn == WayIn::LADDER) {
        GTEST_SKIP() << "sits at once";
    }
    const auto isUp = [&](std::size_t side, float time) {
        for (const Touch& touch : m_plan.m_feet[side]) {
            if (touch.m_leaves < time && time < touch.m_arrives) {
                return true;
            }
        }
        return false;
    };
    for (float time = 0.0f; time < m_plan.m_seconds; time += 0.02f) {
        const bool sits = length(m_plan.bodyAt(time).m_hips - m_plan.bodyAt(m_plan.m_seconds).m_hips) < 0.25f;
        EXPECT_TRUE(sits || !isUp(0, time) || !isUp(1, time)) << time;
    }
}

INSTANTIATE_TEST_SUITE_P(
    AllStyles,
    BoardingTest,
    ::testing::ValuesIn(Vehicles::TestSupport::stylesBetween(BodyStyle::COUPE, BodyStyle::COUNT)),
    [](const ::testing::TestParamInfo<SampleRecipe>& sample) { return sample.param.m_name; });

class SeatPlaceTest : public ::testing::TestWithParam<float> {
protected:
    const DriverPlace m_place = seatPlaceOf(BODY, GetParam());
};

TEST_P(SeatPlaceTest, HasTheFeetOnTheFloorWithinReachOfTheLegs) {
    for (const Vehicles::FootHold& foot : m_place.m_feet) {
        EXPECT_FLOAT_EQ(foot.m_place.y, 0.0f);
        const Vec3 hips{m_place.m_hips.x, GetParam() + BODY.m_hipsSitting, m_place.m_hips.z};
        EXPECT_LT(length(foot.m_place - hips), BODY.m_leg + 0.15f);
        EXPECT_GT(foot.m_place.z, 0.3f);
    }
}

TEST_P(SeatPlaceTest, HasTheHandsOnTheThighs) {
    for (const Vehicles::HandHold& hand : m_place.m_hands) {
        EXPECT_TRUE(hand.m_isFlat);
        EXPECT_GT(hand.m_out.y, 0.8f);
        EXPECT_GT(hand.m_place.y, GetParam());
        EXPECT_LT(hand.m_place.z, m_place.m_feet[0].m_place.z);
    }
}

TEST_P(SeatPlaceTest, IsTakenFromTheFrontWithTheBackToIt) {
    const BoardingSpot spot = standingAt(m_place);
    const BoardingPlan plan = boardingPlanOf(m_place, BODY, spot);

    EXPECT_GT(spot.m_standing.m_place.z, m_place.m_hips.z + 0.25f);
    EXPECT_FLOAT_EQ(spot.m_standing.m_heading, 0.0f);
    EXPECT_NEAR(plan.bodyAt(plan.m_seconds).m_hips.z, m_place.m_hips.z, 0.12f);
    EXPECT_LT(plan.bodyAt(plan.m_seconds).m_hips.y, plan.bodyAt(0.0f).m_hips.y - 0.2f);
}

INSTANTIATE_TEST_SUITE_P(Heights, SeatPlaceTest, ::testing::Values(0.38f, 0.46f, 0.60f));

TEST(PalmAtTest, FacesTheBarWithThePalm) {
    const Transform palm = palmAt(
        {.m_place = {0.2f, 1.0f, 0.5f},
         .m_radius = 0.02f,
         .m_out = {0.0f, 1.0f, 0.0f},
         .m_fingers = {0.0f, 0.0f, 1.0f}});

    EXPECT_NEAR(palm.translation.y, 1.02f, 1.0e-5f);
    EXPECT_LT(length(rotate(palm.rotation, {0.0f, 0.0f, 1.0f}) - Vec3{0.0f, -1.0f, 0.0f}), 1.0e-4f);
    EXPECT_LT(length(rotate(palm.rotation, {0.0f, 1.0f, 0.0f}) - Vec3{0.0f, 0.0f, 1.0f}), 1.0e-4f);
}

}  // namespace
}  // namespace MakersDozen::Riding
