#include <gtest/gtest.h>

#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "SampleRecipes.h"

namespace MakersDozen::Vehicles {
namespace {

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

}  // namespace
}  // namespace MakersDozen::Vehicles
