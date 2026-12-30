#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Physics/Vehicle.h"
#include "MakersDozen/Driving/DrivingSetup.h"
#include "SampleRecipes.h"

namespace MakersDozen::Driving {
namespace {

namespace Physics = Junk::Physics;
using Junk::Core::Aabb;
using Junk::Core::Quat;
using Junk::Core::Vec3;
using Vehicles::BodyStyle;
using Vehicles::VehicleFrame;
using Vehicles::VehicleRecipe;
using Vehicles::TestSupport::everyAircraft;
using Vehicles::TestSupport::everyBoat;
using Vehicles::TestSupport::everyCar;
using Vehicles::TestSupport::everyCycle;
using Vehicles::TestSupport::everyStyleWithWheels;
using Vehicles::TestSupport::nameOf;
using Vehicles::TestSupport::SampleRecipe;
using Vehicles::TestSupport::usual;

constexpr float STEP = 1.0f / 60.0f;
constexpr int SECOND = 60;

/// A vehicle on a wide, level road.
class TestDrive final {
public:
    explicit TestDrive(const VehicleRecipe& recipe) : m_world(Physics::PhysicsWorld::create({.m_maxBodies = 8})) {
        const std::optional<Physics::BodyId> road = m_world->createBody(
            {.m_shape = Physics::Shape::box({400.0f, 1.0f, 400.0f}).value(),
             .m_motion = Physics::MotionType::STATIC,
             .m_position = {0.0f, -1.0f, 0.0f},
             .m_friction = 1.0f});
        EXPECT_TRUE(road.has_value());
        m_vehicle = Physics::Vehicle::create(*m_world, setupOf(recipe, {}, 0).value());
        EXPECT_NE(m_vehicle, nullptr);
    }

    void run(int steps, const Physics::VehicleInput& input = {}) {
        m_vehicle->setInput(input);
        for (int step = 0; step < steps; ++step) {
            ASSERT_TRUE(m_world->step(STEP));
            m_leastUpright = std::min(m_leastUpright, upright());
        }
    }

    void push(float speed) {
        m_world->setLinearVelocity(m_vehicle->body(), {0.0f, 0.0f, speed});
    }

    [[nodiscard]] const Physics::Vehicle& vehicle() const {
        return *m_vehicle;
    }

    [[nodiscard]] Vec3 position() const {
        return m_world->position(m_vehicle->body()).value();
    }

    [[nodiscard]] Vec3 along(const Vec3& direction) const {
        return rotate(m_world->rotation(m_vehicle->body()).value(), direction);
    }

    /// The least that the vehicle has been upright so far: 1 for level and 0 for on its side.
    [[nodiscard]] float leastUpright() const {
        return m_leastUpright;
    }

private:
    [[nodiscard]] float upright() const {
        return along({0.0f, 1.0f, 0.0f}).y;
    }

    std::unique_ptr<Physics::PhysicsWorld> m_world;
    std::unique_ptr<Physics::Vehicle> m_vehicle;
    float m_leastUpright = 1.0f;
};

class EveryVehicleTest : public testing::TestWithParam<SampleRecipe> {};
class EveryCarTest : public testing::TestWithParam<SampleRecipe> {};
class EveryCycleTest : public testing::TestWithParam<SampleRecipe> {};
class EveryBoatTest : public testing::TestWithParam<SampleRecipe> {};
class EveryAircraftTest : public testing::TestWithParam<SampleRecipe> {};

TEST_P(EveryVehicleTest, StandsAsItIsBuilt) {
    TestDrive drive(GetParam().m_recipe);
    drive.run(3 * SECOND);
    EXPECT_NEAR(drive.position().y, 0.0f, 0.03f);
    EXPECT_GT(drive.along({0.0f, 1.0f, 0.0f}).y, std::cos(0.02f));
    for (std::size_t index = 0; index < drive.vehicle().wheelCount(); ++index) {
        EXPECT_TRUE(drive.vehicle().wheel(index).m_contact) << index;
    }
}

TEST_P(EveryCarTest, PullsAwayStraightAndStops) {
    TestDrive drive(GetParam().m_recipe);
    drive.run(SECOND);
    drive.run(6 * SECOND, {.m_forward = 1.0f});
    EXPECT_GT(drive.vehicle().forwardSpeed(), 6.0f);
    EXPECT_NEAR(drive.position().x, 0.0f, 0.5f);
    drive.run(8 * SECOND, {.m_brake = 1.0f});
    EXPECT_NEAR(drive.vehicle().forwardSpeed(), 0.0f, 0.1f);
    EXPECT_GT(drive.leastUpright(), std::cos(0.12f));
}

TEST_P(EveryCarTest, StaysOnItsWheelsInASharpTurn) {
    TestDrive drive(GetParam().m_recipe);
    drive.run(SECOND);
    drive.push(15.0f);
    drive.run(3 * SECOND, {.m_forward = 0.3f, .m_right = 0.7f});
    EXPECT_LT(drive.along({0.0f, 0.0f, 1.0f}).z, 0.5f);
    EXPECT_GT(drive.leastUpright(), std::cos(0.35f));
}

TEST_P(EveryCarTest, CollidesWhereItsBodyIs) {
    const VehicleFrame frame = Vehicles::frameOf(GetParam().m_recipe);
    const std::optional<Physics::Shape> chassis = chassisOf(frame);
    ASSERT_TRUE(chassis.has_value());
    const Aabb bounds = chassis->localBounds();
    EXPECT_NEAR(bounds.max.z, frame.m_nose, 0.06f);
    EXPECT_NEAR(bounds.min.z, std::min(frame.m_tail, frame.m_hullTail), 0.06f);
    EXPECT_NEAR(bounds.max.x, frame.m_halfWidth, 0.06f);
    EXPECT_NEAR(bounds.min.x, -frame.m_halfWidth, 0.06f);
    EXPECT_NEAR(bounds.max.y, frame.m_roofHeight, 0.06f);
    EXPECT_NEAR(bounds.min.y, frame.m_sill, 0.06f);
    EXPECT_LT(chassis->centerOfMass().y, 0.5f * frame.m_roofHeight);
    EXPECT_NEAR(chassis->centerOfMass().x, 0.0f, 0.001f);
}

TEST_P(EveryCycleTest, CollidesWhereItsBodyIs) {
    const VehicleFrame frame = Vehicles::frameOf(GetParam().m_recipe);
    const std::optional<Physics::Shape> chassis = chassisOf(frame);
    ASSERT_TRUE(chassis.has_value());
    const Aabb bounds = chassis->localBounds();
    EXPECT_NEAR(bounds.max.z, frame.m_nose, 0.03f);
    EXPECT_NEAR(bounds.min.z, frame.m_tail, 0.03f);
    EXPECT_NEAR(bounds.max.x, frame.m_halfWidth, 0.09f);
    EXPECT_NEAR(bounds.min.x, -bounds.max.x, 0.001f);
    EXPECT_NEAR(bounds.max.y, frame.m_roofHeight, 0.03f);
    EXPECT_GT(bounds.min.y, 0.07f);
    EXPECT_LT(chassis->centerOfMass().y, 0.7f * frame.m_cycle.m_saddle.y);
    EXPECT_GT(chassis->centerOfMass().y, 0.8f * frame.frontAxle().m_wheelRadius);
}

TEST_P(EveryBoatTest, CollidesWhereItsHullIs) {
    const VehicleFrame frame = Vehicles::frameOf(GetParam().m_recipe);
    const std::optional<Physics::Shape> hull = chassisOf(frame);
    ASSERT_TRUE(hull.has_value());
    const Aabb bounds = hull->localBounds();
    EXPECT_NEAR(bounds.max.z, frame.m_nose, 0.06f);
    EXPECT_NEAR(bounds.min.z, frame.m_tail, 0.35f);
    EXPECT_NEAR(bounds.max.x, frame.m_halfWidth, 0.2f * frame.m_halfWidth);
    EXPECT_NEAR(bounds.min.x, -bounds.max.x, 0.001f);
    EXPECT_LT(bounds.min.y, 0.5f * frame.m_bottom);
    EXPECT_GT(bounds.max.y, 0.8f * frame.m_waist.at(0.0f));
    EXPECT_GE(bounds.max.y, 0.95f * frame.m_boat.m_mastTop.y);
    EXPECT_NEAR(hull->centerOfMass().z, frame.m_boat.m_buoyancy.z, 0.001f);
}

TEST_P(EveryAircraftTest, CollidesWhereItsWingsAndItsRotorAre) {
    const VehicleFrame frame = Vehicles::frameOf(GetParam().m_recipe);
    const Vehicles::AircraftMeasures& aircraft = frame.m_aircraft;
    const std::optional<Physics::Shape> chassis = chassisOf(frame);
    ASSERT_TRUE(chassis.has_value());
    const Aabb bounds = chassis->localBounds();
    const float reach = std::max(aircraft.m_halfSpan, aircraft.m_rotorRadius);
    EXPECT_NEAR(bounds.max.x, reach, 0.06f * reach);
    EXPECT_NEAR(bounds.min.x, -bounds.max.x, 0.01f);
    EXPECT_GT(bounds.max.z, frame.m_nose - 0.21f);
    EXPECT_NEAR(bounds.min.z, frame.m_tail, 0.09f * (frame.m_nose - frame.m_tail));
    EXPECT_GT(bounds.max.y, 0.93f * aircraft.m_finTop.y);
    EXPECT_GT(bounds.min.y, Vehicles::isSeaplane(frame.m_style) ? 1.2f * frame.m_bottom : 0.1f);
}

TEST_P(EveryAircraftTest, StandsFirmlyOnItsUndercarriageOrFloats) {
    const VehicleFrame frame = Vehicles::frameOf(GetParam().m_recipe);
    const std::optional<Physics::Shape> chassis = chassisOf(frame);
    ASSERT_TRUE(chassis.has_value());
    const Vec3 middle = chassis->centerOfMass();
    EXPECT_NEAR(middle.x, 0.0f, 0.001f);
    EXPECT_LT(middle.y, frame.m_roofHeight);
    if (frame.m_axleCount > 0) {
        EXPECT_LT(middle.z, frame.lastAxle().m_along + 0.95f * frame.wheelbase());
        EXPECT_GT(middle.z, frame.lastAxle().m_along + 0.05f * frame.wheelbase());
    } else if (Vehicles::isSeaplane(frame.m_style)) {
        EXPECT_NEAR(middle.z, frame.m_boat.m_buoyancy.z, 0.001f);
    } else {
        EXPECT_GT(middle.z, frame.m_aircraft.m_skid[0].z + 0.2f);
        EXPECT_LT(middle.z, frame.m_aircraft.m_skid[1].z - 0.2f);
    }
}

INSTANTIATE_TEST_SUITE_P(Styles, EveryVehicleTest, testing::ValuesIn(everyStyleWithWheels()), nameOf);
INSTANTIATE_TEST_SUITE_P(Styles, EveryCarTest, testing::ValuesIn(everyCar()), nameOf);
INSTANTIATE_TEST_SUITE_P(Styles, EveryCycleTest, testing::ValuesIn(everyCycle()), nameOf);
INSTANTIATE_TEST_SUITE_P(Styles, EveryBoatTest, testing::ValuesIn(everyBoat()), nameOf);
INSTANTIATE_TEST_SUITE_P(Styles, EveryAircraftTest, testing::ValuesIn(everyAircraft()), nameOf);

TEST(DrivingSetupTest, ABiggerVehicleOfAStyleWeighsMore) {
    const VehicleRecipe recipe = usual(BodyStyle::SALOON);
    for (float VehicleRecipe::*const measure :
         {&VehicleRecipe::m_length, &VehicleRecipe::m_width, &VehicleRecipe::m_height}) {
        VehicleRecipe bigger = recipe;
        bigger.*measure = 1.0f;
        EXPECT_GT(massOf(bigger), 1.02f * massOf(recipe));
    }
    EXPECT_GT(massOf(usual(BodyStyle::LORRY)), 2.0f * massOf(recipe));
}

TEST(DrivingSetupTest, TheAirHoldsALorryBackMoreThanACoupe) {
    const VehicleRecipe coupe = usual(BodyStyle::COUPE);
    const VehicleRecipe lorry = usual(BodyStyle::LORRY);
    const float least = dragOf(coupe, Vehicles::frameOf(coupe));
    EXPECT_GT(least, 0.25f);
    EXPECT_LT(least, 0.45f);
    EXPECT_GT(dragOf(lorry, Vehicles::frameOf(lorry)), 3.0f * least);
}

TEST(DrivingSetupTest, EveryStyleIsAsFastAsOnesOnTheRoad) {
    const auto fastest = [](BodyStyle style) {
        const VehicleRecipe recipe = usual(style);
        return 3.6f * topSpeedOf(recipe, Vehicles::frameOf(recipe));
    };
    EXPECT_NEAR(fastest(BodyStyle::COUPE), 250.0f, 1.0f);
    EXPECT_NEAR(fastest(BodyStyle::SALOON), 230.0f, 15.0f);
    EXPECT_NEAR(fastest(BodyStyle::HATCHBACK), 205.0f, 15.0f);
    EXPECT_NEAR(fastest(BodyStyle::VAN), 165.0f, 10.0f);
    EXPECT_NEAR(fastest(BodyStyle::LORRY), 110.0f, 10.0f);
    EXPECT_NEAR(fastest(BodyStyle::SCOOTER), 100.0f, 10.0f);
    EXPECT_NEAR(fastest(BodyStyle::RACING_BIKE), 299.0f, 5.0f);
    EXPECT_NEAR(fastest(BodyStyle::DIRT_BIKE), 140.0f, 10.0f);
    EXPECT_NEAR(fastest(BodyStyle::QUAD_BIKE), 110.0f, 10.0f);
    EXPECT_NEAR(fastest(BodyStyle::BICYCLE), 40.0f, 5.0f);
}

TEST(DrivingSetupTest, EveryAircraftIsAsFastAsOnesInTheAir) {
    const auto fastest = [](BodyStyle style) {
        const VehicleRecipe recipe = usual(style);
        return 3.6f * topSpeedOf(recipe, Vehicles::frameOf(recipe));
    };
    EXPECT_NEAR(fastest(BodyStyle::LIGHT_HELICOPTER), 245.0f, 5.0f);
    EXPECT_NEAR(fastest(BodyStyle::TRANSPORT_HELICOPTER), 295.0f, 5.0f);
    EXPECT_NEAR(fastest(BodyStyle::AIRLINER), 650.0f, 10.0f);
    EXPECT_NEAR(fastest(BodyStyle::REGIONAL_AIRLINER), 520.0f, 10.0f);
    EXPECT_NEAR(fastest(BodyStyle::FIGHTER), 1470.0f, 20.0f);
    EXPECT_NEAR(fastest(BodyStyle::TWIN_FIGHTER), 1400.0f, 20.0f);
    EXPECT_NEAR(fastest(BodyStyle::FLOATPLANE), 250.0f, 5.0f);
    EXPECT_NEAR(fastest(BodyStyle::FLYING_BOAT), 345.0f, 5.0f);
}

TEST(DrivingSetupTest, StrongerEnginesFlyFaster) {
    for (const BodyStyle style : {BodyStyle::LIGHT_HELICOPTER, BodyStyle::AIRLINER, BodyStyle::FLOATPLANE}) {
        VehicleRecipe strong = usual(style);
        strong.m_power = 1.0f;
        VehicleRecipe weak = usual(style);
        weak.m_power = -1.0f;
        const auto fastest = [](const VehicleRecipe& recipe) { return topSpeedOf(recipe, Vehicles::frameOf(recipe)); };
        EXPECT_GT(fastest(strong), 1.03f * fastest(usual(style)));
        EXPECT_LT(fastest(weak), 0.97f * fastest(usual(style)));
        VehicleRecipe limited = usual(style);
        limited.m_topSpeed = -1.0f;
        EXPECT_LT(fastest(limited), 0.95f * fastest(usual(style)));
    }
}

TEST(DrivingSetupTest, EveryBoatIsAsFastAsOnesOnTheWater) {
    const auto fastest = [](BodyStyle style) {
        const VehicleRecipe recipe = usual(style);
        return 3.6f * topSpeedOf(recipe, Vehicles::frameOf(recipe));
    };
    EXPECT_NEAR(fastest(BodyStyle::ROWING_BOAT), 6.0f, 1.0f);
    EXPECT_NEAR(fastest(BodyStyle::KAYAK), 7.5f, 1.0f);
    EXPECT_NEAR(fastest(BodyStyle::JET_SKI), 92.0f, 8.0f);
    EXPECT_NEAR(fastest(BodyStyle::INFLATABLE_BOAT), 60.0f, 8.0f);
    EXPECT_NEAR(fastest(BodyStyle::MOTOR_BOAT), 62.0f, 8.0f);
    EXPECT_NEAR(fastest(BodyStyle::SAILING_DINGHY), 8.5f, 1.5f);
    EXPECT_NEAR(fastest(BodyStyle::CATAMARAN), 14.5f, 3.0f);
    EXPECT_NEAR(fastest(BodyStyle::SAILING_YACHT), 7.5f, 1.5f);
}

TEST(DrivingSetupTest, ItsPushAndItsLoadDecideHowFastABoatGoes) {
    const auto speedWith = [](BodyStyle style, float VehicleRecipe::*number, float value) {
        VehicleRecipe recipe = usual(style);
        recipe.*number = value;
        return topSpeedOf(recipe, Vehicles::frameOf(recipe));
    };
    for (const BodyStyle style : {BodyStyle::KAYAK, BodyStyle::MOTOR_BOAT}) {
        EXPECT_GT(
            speedWith(style, &VehicleRecipe::m_power, 0.5f), 1.1f * speedWith(style, &VehicleRecipe::m_power, 0.0f));
    }
    EXPECT_GT(
        speedWith(BodyStyle::CATAMARAN, &VehicleRecipe::m_sailSize, 1.0f),
        1.1f * speedWith(BodyStyle::CATAMARAN, &VehicleRecipe::m_sailSize, -1.0f));
    EXPECT_LT(
        speedWith(BodyStyle::MOTOR_BOAT, &VehicleRecipe::m_length, 1.0f),
        speedWith(BodyStyle::MOTOR_BOAT, &VehicleRecipe::m_length, -1.0f));
}

TEST(DrivingSetupTest, ItsLimiterAndItsPowerDecideHowFastItGoes) {
    VehicleRecipe recipe = usual(BodyStyle::SALOON);
    const VehicleFrame frame = Vehicles::frameOf(recipe);
    const float before = topSpeedOf(recipe, frame);

    recipe.m_topSpeed = -1.0f;
    EXPECT_NEAR(topSpeedOf(recipe, frame), limiterOf(recipe), 0.01f);
    EXPECT_LT(limiterOf(recipe), before);

    recipe.m_topSpeed = 1.0f;
    EXPECT_NEAR(topSpeedOf(recipe, frame), before, 0.01f);
    recipe.m_power = 1.0f;
    EXPECT_GT(topSpeedOf(recipe, frame), 1.15f * before);
}

TEST(DrivingSetupTest, AStrongerEnginePullsHarder) {
    const auto speedAfterPulling = [](float power) {
        VehicleRecipe recipe = usual(BodyStyle::OFF_ROADER);
        recipe.m_power = power;
        TestDrive drive(recipe);
        drive.run(SECOND);
        drive.run(8 * SECOND, {.m_forward = 1.0f});
        return drive.vehicle().forwardSpeed();
    };
    EXPECT_GT(speedAfterPulling(1.0f), 1.3f * speedAfterPulling(-1.0f));
}

TEST(DrivingSetupTest, GrippierTyresTurnTighter) {
    const auto turnAfterSteering = [](float grip) {
        VehicleRecipe recipe = usual(BodyStyle::SALOON);
        recipe.m_grip = grip;
        TestDrive drive(recipe);
        drive.run(SECOND);
        drive.push(25.0f);
        drive.run(SECOND, {.m_right = 0.5f});
        return -drive.along({0.0f, 0.0f, 1.0f}).x;
    };
    EXPECT_GT(turnAfterSteering(1.0f), 1.15f * turnAfterSteering(-1.0f));
}

TEST(DrivingSetupTest, StifferSpringsLeanLessInATurn) {
    const auto leanInATurn = [](float suspension) {
        VehicleRecipe recipe = usual(BodyStyle::SALOON);
        recipe.m_suspension = suspension;
        TestDrive drive(recipe);
        drive.run(SECOND);
        drive.push(20.0f);
        drive.run(SECOND, {.m_right = 0.3f});
        return std::acos(drive.leastUpright());
    };
    EXPECT_LT(leanInATurn(1.0f), 0.8f * leanInATurn(-1.0f));
}

TEST(DrivingSetupTest, StartsWhereItIsPut) {
    const Junk::Core::Transform place{
        .translation = {3.0f, 0.5f, -7.0f}, .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 1.0f)};
    const std::optional<Physics::VehicleDesc> desc = setupOf(usual(BodyStyle::VAN), place, 5);
    ASSERT_TRUE(desc.has_value());
    EXPECT_EQ(desc->m_position, place.translation);
    EXPECT_EQ(desc->m_rotation, place.rotation);
    EXPECT_EQ(desc->m_layer, 5);
}

}  // namespace
}  // namespace MakersDozen::Driving
