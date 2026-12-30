#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "SampleRecipes.h"

namespace MakersDozen::Vehicles {
namespace {

using TestSupport::everyBoat;
using TestSupport::everyCar;
using TestSupport::everyCycle;
using TestSupport::SampleRecipe;
using TestSupport::usual;

class VehicleFrameTest : public testing::TestWithParam<SampleRecipe> {};

TEST_P(VehicleFrameTest, FitsTogether) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);

    EXPECT_GT(frame.m_archRadius, frame.frontAxle().m_wheelRadius);
    EXPECT_GT(frame.frontAxle().m_wheelRadius, frame.frontAxle().m_rimRadius);
    EXPECT_GT(frame.m_sill, 0.08f);
    EXPECT_GT(frame.m_nose, frame.frontAxle().m_along + frame.frontAxle().m_wheelRadius);
    EXPECT_LT(frame.m_tail, frame.lastAxle().m_along - 0.5f * frame.frontAxle().m_wheelRadius);
    EXPECT_LE(frame.m_tail, frame.m_hullTail);
    EXPECT_GT(frame.m_cowl, frame.m_roofFront);
    EXPECT_GT(frame.m_roofFront, frame.m_roofRear);
    EXPECT_GE(frame.m_roofRear, frame.m_rearBase);
    for (const float along : {frame.m_cowl, frame.m_roofFront, frame.m_roofRear}) {
        EXPECT_GT(frame.m_roofHeight, frame.m_waist.at(along) + 0.25f) << along;
    }
}

TEST_P(VehicleFrameTest, HasDoorsBetweenItsArches) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);

    const float last = frame.m_doorSeams[frame.m_doorsPerSide];
    EXPECT_LT(frame.m_doorSeams[0], frame.frontAxle().m_along - frame.frontAxle().m_wheelRadius);
    EXPECT_GT(last, frame.lastAxle().m_along);
    for (std::size_t door = 0; door < frame.m_doorsPerSide; ++door) {
        EXPECT_GT(frame.m_doorSeams[door], frame.m_doorSeams[door + 1] + 0.5f) << door;
    }
}

TEST_P(VehicleFrameTest, StandsOnTheGroundAroundItsMiddle) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);

    EXPECT_NEAR(frame.frontAxle().m_along, -frame.lastAxle().m_along, 1.0e-4f);
    EXPECT_NEAR(frame.wheelbase(), 2.0f * frame.frontAxle().m_along, 1.0e-4f);
    for (std::size_t axle = 0; axle < frame.m_axleCount; ++axle) {
        const auto left = frame.wheelMiddle(axle, true);
        const auto right = frame.wheelMiddle(axle, false);
        EXPECT_FLOAT_EQ(left.y, frame.frontAxle().m_wheelRadius);
        EXPECT_GT(left.x, 0.0f);
        EXPECT_FLOAT_EQ(right.x, -left.x);
        EXPECT_FLOAT_EQ(right.z, left.z);
    }
}

/// What is particular to vehicles that are ridden.
class CycleFrameTest : public testing::TestWithParam<SampleRecipe> {};

TEST_P(CycleFrameTest, StandsOnTheGroundAroundItsMiddle) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);

    EXPECT_NEAR(frame.frontAxle().m_along, -frame.lastAxle().m_along, 1.0e-4f);
    for (std::size_t axle = 0; axle < frame.m_axleCount; ++axle) {
        const Axle& its = frame.m_axles[axle];
        EXPECT_FLOAT_EQ(frame.wheelMiddle(axle, true).y, its.m_wheelRadius);
        EXPECT_FLOAT_EQ(frame.wheelMiddle(axle, true).x, its.m_isSingle ? 0.0f : its.m_across);
        EXPECT_EQ(its.m_isSingle, frame.m_style != BodyStyle::QUAD_BIKE);
        EXPECT_TRUE(frame.hasWheel(axle, true));
        EXPECT_EQ(frame.hasWheel(axle, false), !its.m_isSingle);
    }
}

TEST_P(CycleFrameTest, TurnsItsWheelsFreeOfEachOther) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    const Axle& front = frame.frontAxle();
    const Axle& rear = frame.lastAxle();

    EXPECT_GT(frame.wheelbase(), front.m_wheelRadius + rear.m_wheelRadius + 0.05f);
    for (const Axle& axle : {front, rear}) {
        EXPECT_GT(axle.m_wheelRadius, axle.m_rimRadius + 0.01f);
        EXPECT_GT(frame.m_cycle.m_saddle.y, 2.0f * axle.m_wheelRadius);
    }
    EXPECT_GT(frame.m_nose, front.m_along);
    EXPECT_LT(frame.m_tail, rear.m_along);
}

TEST_P(CycleFrameTest, HasItsRiderBetweenTheHandlebarsAndTheRearWheel) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    const CycleMeasures& cycle = frame.m_cycle;

    EXPECT_GT(cycle.m_grip.z, cycle.m_saddle.z + 0.30f);
    EXPECT_LT(cycle.m_grip.z, cycle.m_saddle.z + 0.95f);
    EXPECT_GT(cycle.m_grip.x, 0.18f);
    EXPECT_LE(cycle.m_grip.x, frame.m_halfWidth + 1.0e-3f);
    EXPECT_GT(cycle.m_saddle.y, cycle.m_peg.y + 0.30f);
    EXPECT_LT(cycle.m_headAxis.z, 0.0f);
    EXPECT_NEAR(length(cycle.m_headAxis), 1.0f, 1.0e-4f);
}

INSTANTIATE_TEST_SUITE_P(EveryCycle, CycleFrameTest, testing::ValuesIn(everyCycle()), TestSupport::nameOf);

INSTANTIATE_TEST_SUITE_P(EveryCar, VehicleFrameTest, testing::ValuesIn(everyCar()), TestSupport::nameOf);

/// What is particular to vehicles that float.
class BoatFrameTest : public testing::TestWithParam<SampleRecipe> {};

TEST_P(BoatFrameTest, FloatsAroundItsMiddle) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);

    EXPECT_EQ(frame.m_axleCount, 0U);
    EXPECT_NEAR(frame.m_nose, -frame.m_tail, 0.30f);
    EXPECT_LT(frame.m_bottom, -0.03f);
    EXPECT_GT(frame.m_roofHeight, 0.1f);
}

TEST_P(BoatFrameTest, PressesAsMuchWaterAwayAsItIsHeavy) {
    const BoatMeasures boat = frameOf(GetParam().m_recipe).m_boat;
    float volume = 0.0f;
    float across = 0.0f;
    for (const HullPatch& patch : boat.m_patches) {
        const float under = std::clamp(-patch.m_middle.y, 0.0f, patch.m_height) * patch.m_area;
        volume += under;
        across += under * patch.m_middle.x;
        EXPECT_NEAR(length(patch.m_normal), 1.0f, 1.0e-3f);
        EXPECT_LE(patch.m_normal.y, 0.0f);
    }
    EXPECT_NEAR(1000.0f * volume, boat.m_load, 0.03f * boat.m_load);
    EXPECT_NEAR(across, 0.0f, 0.001f);
    EXPECT_LT(boat.m_buoyancy.y, 0.0f);
}

TEST_P(BoatFrameTest, HasRoomInsideOfItsHullWhereItIsOpen) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    const HullRoom& room = frame.m_boat.m_room;
    EXPECT_NE(frame.m_boat.m_isOpen, frame.m_style == BodyStyle::JET_SKI || frame.m_style == BodyStyle::CATAMARAN);
    if (!frame.m_boat.m_isOpen) {
        return;
    }
    EXPECT_GT(room.m_rear, frame.m_tail - 0.05f);
    EXPECT_LT(room.m_front, frame.m_nose + 0.05f);
    EXPECT_GE(room.m_bottom, frame.m_bottom - 0.01f);
    EXPECT_GT(room.m_top, 0.05f);
    const std::array<float, HullRoom::HEIGHTS>& middle = room.m_halfWidths[HullRoom::PLACES / 2];
    EXPECT_GT(middle.back(), 0.55f * frame.m_halfWidth);
    EXPECT_LT(middle.back(), frame.m_halfWidth);
    EXPECT_GE(middle.back(), middle.front());
}

TEST_P(BoatFrameTest, HasWhatPushesAndSteersItInTheWater) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    const BoatMeasures& boat = frame.m_boat;
    if (isSailed(frame.m_style)) {
        EXPECT_GT(boat.m_mainSail.m_area, boat.m_jib.m_area);
        EXPECT_GT(boat.m_mastTop.y, 4.5f);
        EXPECT_GT(boat.m_mastTop.y, 3.0f * boat.m_mainSail.m_middle.y / 2.0f);
        EXPECT_GT(boat.m_hiking, 0.1f);
        EXPECT_LT(boat.m_rudder.m_middle.z, boat.m_keel.m_middle.z - 1.0f);
        EXPECT_LT(boat.m_rudder.m_middle.y, 0.0f);
    } else {
        EXPECT_EQ(boat.m_mainSail.m_area, 0.0f);
        EXPECT_EQ(boat.m_mastTop.y, 0.0f);
    }
    if (isRowed(frame.m_style)) {
        EXPECT_EQ(boat.m_push.y, 0.0f);
        EXPECT_LT(std::abs(boat.m_push.z - boat.m_crew.z), 1.8f);
    } else if (!isSailed(frame.m_style)) {
        EXPECT_LT(boat.m_push.y, 0.0f);
        EXPECT_LT(boat.m_push.z, 0.7f * frame.m_tail);
    }
    EXPECT_EQ(boat.m_push.x, 0.0f);
    EXPECT_GT(boat.m_keel.m_area, 0.0f);
}

INSTANTIATE_TEST_SUITE_P(EveryBoat, BoatFrameTest, testing::ValuesIn(everyBoat()), TestSupport::nameOf);

TEST(VehicleFrameStyleTest, IsAsLargeAsRealBoats) {
    struct Size {
        BodyStyle m_style;
        float m_leastLength;
        float m_mostLength;
        float m_leastWidth;
        float m_mostWidth;
        float m_leastLoad;
        float m_mostLoad;
    };
    for (const Size& size :
         {Size{BodyStyle::ROWING_BOAT, 3.4f, 4.0f, 1.3f, 1.7f, 130.0f, 280.0f},
          Size{BodyStyle::KAYAK, 4.8f, 5.4f, 0.50f, 0.70f, 90.0f, 140.0f},
          Size{BodyStyle::JET_SKI, 2.8f, 3.5f, 1.05f, 1.30f, 270.0f, 460.0f},
          Size{BodyStyle::INFLATABLE_BOAT, 3.3f, 4.3f, 1.65f, 2.15f, 200.0f, 500.0f},
          Size{BodyStyle::MOTOR_BOAT, 5.4f, 6.7f, 2.1f, 2.6f, 1000.0f, 1700.0f},
          Size{BodyStyle::SAILING_DINGHY, 4.5f, 5.0f, 1.7f, 2.0f, 220.0f, 360.0f},
          Size{BodyStyle::CATAMARAN, 4.8f, 5.3f, 2.3f, 2.5f, 200.0f, 330.0f},
          Size{BodyStyle::SAILING_YACHT, 6.2f, 7.0f, 2.3f, 2.6f, 850.0f, 1500.0f}}) {
        const VehicleFrame frame = frameOf(usual(size.m_style));
        const auto style = static_cast<int>(size.m_style);
        EXPECT_GT(frame.m_nose - frame.m_tail, size.m_leastLength) << style;
        EXPECT_LT(frame.m_nose - frame.m_tail, size.m_mostLength) << style;
        EXPECT_GT(2.0f * frame.m_halfWidth, size.m_leastWidth) << style;
        EXPECT_LT(2.0f * frame.m_halfWidth, size.m_mostWidth) << style;
        EXPECT_GT(frame.m_boat.m_load, size.m_leastLoad) << style;
        EXPECT_LT(frame.m_boat.m_load, size.m_mostLoad) << style;
    }
}

TEST(VehicleFrameStyleTest, IsLongerAndHigherWhenAsked) {
    VehicleRecipe small;
    VehicleRecipe large;
    small.m_length = -1.0f;
    small.m_height = -1.0f;
    large.m_length = 1.0f;
    large.m_height = 1.0f;

    const VehicleFrame less = frameOf(small);
    const VehicleFrame more = frameOf(large);

    EXPECT_GT(more.m_nose - more.m_tail, less.m_nose - less.m_tail + 0.2f);
    EXPECT_GT(more.m_roofHeight, less.m_roofHeight + 0.05f);
}

TEST(VehicleFrameStyleTest, IsAsLargeAsRealOnes) {
    struct Size {
        BodyStyle m_style;
        float m_leastLength;
        float m_mostLength;
        float m_leastHeight;
        float m_mostHeight;
    };
    for (const Size& size :
         {Size{BodyStyle::COUPE, 4.1f, 4.9f, 1.15f, 1.40f},
          Size{BodyStyle::SALOON, 4.4f, 5.1f, 1.35f, 1.55f},
          Size{BodyStyle::HATCHBACK, 3.7f, 4.5f, 1.40f, 1.60f},
          Size{BodyStyle::OFF_ROADER, 4.2f, 5.1f, 1.65f, 2.05f},
          Size{BodyStyle::VAN, 4.6f, 6.2f, 1.80f, 2.80f},
          Size{BodyStyle::LORRY, 5.8f, 9.0f, 1.90f, 3.60f}}) {
        const VehicleFrame frame = frameOf(usual(size.m_style));
        const auto style = static_cast<int>(size.m_style);
        EXPECT_GT(frame.m_nose - frame.m_tail, size.m_leastLength) << style;
        EXPECT_LT(frame.m_nose - frame.m_tail, size.m_mostLength) << style;
        EXPECT_GT(frame.m_roofHeight, size.m_leastHeight) << style;
        EXPECT_LT(frame.m_roofHeight, size.m_mostHeight) << style;
        EXPECT_GT(2.0f * frame.m_halfWidth, 1.6f) << style;
        EXPECT_LT(2.0f * frame.m_halfWidth, 2.55f) << style;
    }
}

TEST(VehicleFrameStyleTest, IsAsLargeAsRealCycles) {
    struct Size {
        BodyStyle m_style;
        float m_leastWheelbase;
        float m_mostWheelbase;
        float m_leastSaddle;
        float m_mostSaddle;
        float m_mostWidth;
    };
    for (const Size& size :
         {Size{BodyStyle::SCOOTER, 1.20f, 1.42f, 0.74f, 0.82f, 0.80f},
          Size{BodyStyle::RACING_BIKE, 1.38f, 1.50f, 0.80f, 0.86f, 0.82f},
          Size{BodyStyle::DIRT_BIKE, 1.44f, 1.53f, 0.92f, 0.99f, 0.88f},
          Size{BodyStyle::QUAD_BIKE, 1.20f, 1.35f, 0.76f, 0.90f, 1.25f},
          Size{BodyStyle::BICYCLE, 0.96f, 1.08f, 0.90f, 1.05f, 0.74f}}) {
        const VehicleFrame frame = frameOf(usual(size.m_style));
        const auto style = static_cast<int>(size.m_style);
        EXPECT_GT(frame.wheelbase(), size.m_leastWheelbase) << style;
        EXPECT_LT(frame.wheelbase(), size.m_mostWheelbase) << style;
        EXPECT_GT(frame.m_cycle.m_saddle.y, size.m_leastSaddle) << style;
        EXPECT_LT(frame.m_cycle.m_saddle.y, size.m_mostSaddle) << style;
        EXPECT_LT(2.0f * frame.m_halfWidth, size.m_mostWidth) << style;
    }
}

TEST(VehicleFrameStyleTest, TurnsTheWheelsTheEngineIsConnectedTo) {
    VehicleRecipe recipe;
    recipe.m_drive = Drive::FRONT;
    EXPECT_TRUE(frameOf(recipe).frontAxle().m_isDriven);
    EXPECT_FALSE(frameOf(recipe).lastAxle().m_isDriven);

    recipe.m_drive = Drive::REAR;
    EXPECT_FALSE(frameOf(recipe).frontAxle().m_isDriven);
    EXPECT_TRUE(frameOf(recipe).lastAxle().m_isDriven);

    recipe.m_drive = Drive::ALL;
    EXPECT_TRUE(frameOf(recipe).frontAxle().m_isDriven);
    EXPECT_TRUE(frameOf(recipe).lastAxle().m_isDriven);
}

TEST(VehicleFrameStyleTest, SteersWithTheFrontAxleOnly) {
    const VehicleFrame frame = frameOf(usual(BodyStyle::LORRY));

    EXPECT_TRUE(frame.frontAxle().m_steers);
    EXPECT_FALSE(frame.lastAxle().m_steers);
    EXPECT_TRUE(frame.lastAxle().m_isTwin);
}

TEST(VehicleFrameStyleTest, TakesTheSpaceOfItsWingsItsRotorsAndItsMast) {
    const Junk::Core::Aabb car = frameOf(VehicleRecipe{}).extent();
    const VehicleFrame saloon = frameOf(VehicleRecipe{});
    EXPECT_FLOAT_EQ(car.max.x, saloon.m_halfWidth);
    EXPECT_FLOAT_EQ(car.min.x, -saloon.m_halfWidth);
    EXPECT_FLOAT_EQ(car.max.y, saloon.m_roofHeight);
    EXPECT_FLOAT_EQ(car.max.z, saloon.m_nose);
    EXPECT_FLOAT_EQ(car.min.z, saloon.m_tail);

    const VehicleFrame yacht = frameOf({.m_body = BodyStyle::SAILING_YACHT});
    EXPECT_FLOAT_EQ(yacht.extent().max.y, yacht.m_boat.m_mastTop.y);

    const VehicleFrame plane = frameOf({.m_body = BodyStyle::AIRLINER});
    EXPECT_FLOAT_EQ(plane.extent().max.x, plane.m_aircraft.m_halfSpan);
    EXPECT_FLOAT_EQ(plane.extent().max.y, plane.m_aircraft.m_finTop.y);

    const VehicleFrame helicopter = frameOf({.m_body = BodyStyle::LIGHT_HELICOPTER});
    const AircraftMeasures& flies = helicopter.m_aircraft;
    EXPECT_FLOAT_EQ(helicopter.extent().max.z, flies.m_rotor.z + flies.m_rotorRadius);
    EXPECT_LE(helicopter.extent().min.z, flies.m_tailRotor.z - flies.m_tailRotorRadius);
}

}  // namespace
}  // namespace MakersDozen::Vehicles
