#include <gtest/gtest.h>

#include <numbers>

#include "MakersDozen/Vehicles/VehiclePlace.h"
#include "SampleRecipes.h"

namespace MakersDozen::Vehicles {
namespace {

TEST(VehiclePlaceTest, PutsEveryWheelWhereItsAxleIs) {
    const VehicleFrame frame = frameOf(VehicleRecipe{});

    const VehiclePlace place = levelPlace(frame, {.translation = {3.0f, 1.0f, 2.0f}}, 0.3f);

    EXPECT_FLOAT_EQ(place.m_body.translation.x, 3.0f);
    EXPECT_EQ(place.m_wheels[wheelIndex(0, true)].m_middle, frame.wheelMiddle(0, true));
    EXPECT_EQ(place.m_wheels[wheelIndex(1, false)].m_middle, frame.wheelMiddle(1, false));
}

TEST(VehiclePlaceTest, SteersTheFrontWheelsOnly) {
    const VehiclePlace place = levelPlace(frameOf(VehicleRecipe{}), {}, 0.3f);

    EXPECT_FLOAT_EQ(place.m_wheels[wheelIndex(0, true)].m_steer, 0.3f);
    EXPECT_FLOAT_EQ(place.m_wheels[wheelIndex(0, false)].m_steer, 0.3f);
    EXPECT_FLOAT_EQ(place.m_wheels[wheelIndex(1, true)].m_steer, 0.0f);
}

TEST(VehiclePlaceTest, RollsTheWheelsOverTheGroundTheyCover) {
    const VehicleFrame frame = frameOf(VehicleRecipe{});
    const float quarter = 0.5f * std::numbers::pi_v<float> * frame.frontAxle().m_wheelRadius;

    EXPECT_NEAR(levelPlace(frame, {}, 0.0f, quarter).m_wheels[0].m_roll, 0.5f * std::numbers::pi_v<float>, 1.0e-4f);
    EXPECT_NEAR(
        levelPlace(frame, {}, 0.0f, 17.0f * quarter).m_wheels[0].m_roll, 0.5f * std::numbers::pi_v<float>, 1.0e-3f);
}

TEST(VehiclePlaceTest, HasTheSailsOfABoatOut) {
    const VehiclePlace place = levelPlace(frameOf(TestSupport::usual(BodyStyle::SAILING_DINGHY)), {}, 0.2f);

    EXPECT_FLOAT_EQ(place.m_boat.m_steer, 0.2f);
    EXPECT_GT(place.m_boat.m_boom, 0.1f);
    EXPECT_GT(place.m_boat.m_jib, 0.1f);
}

}  // namespace
}  // namespace MakersDozen::Vehicles
