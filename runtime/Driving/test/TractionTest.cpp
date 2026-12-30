#include <gtest/gtest.h>

#include <limits>

#include "MakersDozen/Driving/DrivingSetup.h"
#include "SampleRecipes.h"
#include "Traction.h"

namespace MakersDozen::Driving {
namespace {

namespace Physics = Junk::Physics;
using Vehicles::BodyStyle;
using Vehicles::TestSupport::usual;

constexpr float GRAVITY = 9.81f;

Physics::VehicleDesc racingBike() {
    return setupOf(usual(BodyStyle::RACING_BIKE), {}, 0).value();
}

TEST(TractionTest, KeepsTheFrontWheelOfARacingBikeOnTheGround) {
    const Physics::VehicleDesc desc = racingBike();
    const Junk::Core::Vec3 middle = desc.m_chassis.centerOfMass();
    const Physics::WheelDesc& rear = desc.m_wheels.back();
    const float first = desc.m_gearRatios[0] * desc.m_differentialRatio;

    const float pull = Traction(desc).mostTorque(1) * first / rear.m_radius;

    const float lifts = desc.m_mass * GRAVITY * (middle.z - rear.m_position.z) / middle.y;
    EXPECT_LT(pull, 0.95f * lifts);
    EXPECT_GT(pull, 0.6f * lifts);
    EXPECT_LT(pull / first * rear.m_radius, desc.m_engineTorque);
}

TEST(TractionTest, LetsTheEnginePullHarderInAHigherGear) {
    const Physics::VehicleDesc desc = racingBike();
    const Traction traction(desc);
    for (int gear = 2; gear <= static_cast<int>(desc.m_gearRatios.size()); ++gear) {
        EXPECT_GT(traction.mostTorque(gear), traction.mostTorque(gear - 1)) << gear;
    }
}

TEST(TractionTest, HoldsBackLessWithTyresThatGripMore) {
    Physics::VehicleDesc desc = racingBike();
    desc.m_wheels.back().m_grip = 0.4f;
    const float slippery = Traction(desc).mostTorque(1);
    desc.m_wheels.back().m_grip = 0.6f;
    EXPECT_GT(Traction(desc).mostTorque(1), 1.1f * slippery);
}

TEST(TractionTest, HoldsNothingBackOutOfItsForwardGears) {
    const Traction traction(racingBike());
    for (const int gear : {-1, 0, 99}) {
        EXPECT_EQ(traction.mostTorque(gear), std::numeric_limits<float>::max()) << gear;
    }
}

}  // namespace
}  // namespace MakersDozen::Driving
