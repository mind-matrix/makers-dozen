#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/RhiVulkan/VulkanContext.h"
#include "MakersDozen/Driving/DrivenVehicle.h"
#include "MakersDozen/Driving/DrivingSetup.h"
#include "MakersDozen/Vehicles/VehicleKit.h"
#include "MakersDozen/Water/Lake.h"
#include "SampleRecipes.h"

namespace MakersDozen::Driving {
namespace {

namespace Physics = Junk::Physics;
namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Vehicles::BodyStyle;
using Vehicles::Part;
using Vehicles::PartSet;
using Vehicles::setOf;
using Vehicles::Vehicle;
using Vehicles::VehicleKit;
using Vehicles::VehicleRecipe;
using Vehicles::TestSupport::everyAircraft;
using Vehicles::TestSupport::SampleRecipe;
using Vehicles::TestSupport::usual;

constexpr float STEP = 1.0f / 60.0f;
constexpr int SECOND = 60;
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Water::Weather CALM{.m_waves = 0.0f, .m_wind = {0.001f, 0.0f, 0.0f}, .m_gusts = 0.0f};
constexpr Water::Weather WINDY{.m_waves = 1.0f, .m_wind = {6.0f, 0.0f, 0.0f}, .m_gusts = 0.4f};
constexpr Controls OPEN{.m_throttle = 1.0f};
constexpr Controls RISE{.m_throttle = 1.0f, .m_climb = 1.0f};
/// The longest that a plane takes to be at the height of `flown`, in seconds.
constexpr int LONGEST_START = 75;

/// Flies aircraft from a large plain, or from a lake. They need a device to be drawn with: the tests are skipped
/// without.
class FlightIntegrationTest : public testing::Test {
protected:
    static void SetUpTestSuite() {
        s_device = Junk::RhiVulkan::createVulkanDevice(
            {.m_validation = false,
             .m_onError = [](Rhi::DeviceError, std::string_view message) { ADD_FAILURE() << message; }});
    }

    static void TearDownTestSuite() {
        s_device.reset();
    }

    void SetUp() override {
        if (s_device == nullptr) {
            GTEST_SKIP() << "no Vulkan device";
        }
        m_renderer = Render::ForwardRenderer::create(
            *s_device, {.m_colorFormat = Rhi::TextureFormat::RGBA8_UNORM, .m_sampleCount = 1});
        ASSERT_NE(m_renderer, nullptr);
        m_scene = Render::SceneGraph::create(256);
        m_kit = VehicleKit::create(*m_renderer, *m_scene, Render::QualityTier::LOW, 2);
        ASSERT_NE(m_kit, nullptr);
        m_vehicle = m_kit->vehicle(usual(BodyStyle::AIRLINER));
        ASSERT_NE(m_vehicle, nullptr);
    }

    /// An aircraft of `recipe` in a world of its own, on the ground or on the lake.
    [[nodiscard]] std::unique_ptr<DrivenVehicle> parked(
        const VehicleRecipe& recipe,
        const Water::Weather& weather = CALM) {
        EXPECT_TRUE(m_vehicle->show(recipe));
        m_vehicle->repair();
        m_lake = Water::Lake(weather);
        m_world = Physics::PhysicsWorld::create({.m_maxBodies = 64});
        const bool isAfloat = Vehicles::isSeaplane(recipe.m_body);
        EXPECT_TRUE(m_world
                        ->createBody(
                            {.m_shape = *Physics::Shape::box({20000.0f, 1.0f, 20000.0f}),
                             .m_motion = Physics::MotionType::STATIC,
                             .m_position = {0.0f, isAfloat ? -11.0f : -1.0f, 0.0f},
                             .m_friction = 0.9f})
                        .has_value());
        std::unique_ptr<DrivenVehicle> aircraft =
            DrivenVehicle::create(*m_world, *m_vehicle, {}, {.m_lake = isAfloat ? &m_lake : nullptr});
        EXPECT_NE(aircraft, nullptr);
        return aircraft;
    }

    /// Steps the world; the result has the bits of the parts that came off.
    PartSet run(DrivenVehicle& aircraft, int steps, const Controls& controls = {}) {
        PartSet torn = 0;
        for (int step = 0; step < steps; ++step) {
            m_lake.wakes().follow(aircraft.place().m_body.translation);
            aircraft.drive(controls, STEP);
            EXPECT_TRUE(m_world->step(STEP));
            torn |= aircraft.advance(STEP);
            m_lake.advance(STEP);
        }
        return torn;
    }

    /// An aircraft of `recipe` that has flown up to `height` metres and holds that.
    [[nodiscard]] std::unique_ptr<DrivenVehicle> flown(const VehicleRecipe& recipe, float height) {
        std::unique_ptr<DrivenVehicle> aircraft = parked(recipe);
        const bool isHelicopter = Vehicles::isHelicopter(recipe.m_body);
        for (int second = 0; second < LONGEST_START && aircraft->height() < height; ++second) {
            run(*aircraft, SECOND, isHelicopter ? Controls{.m_climb = 1.0f} : RISE);
        }
        EXPECT_GE(aircraft->height(), height);
        run(*aircraft, 10 * SECOND);
        return aircraft;
    }

    void buildWall(float ahead, float height) {
        EXPECT_TRUE(m_world
                        ->createBody(
                            {.m_shape = *Physics::Shape::box({40.0f, 0.5f * height, 1.0f}),
                             .m_motion = Physics::MotionType::STATIC,
                             .m_position = {0.0f, 0.5f * height, ahead}})
                        .has_value());
    }

    /// 1 for level and -1 for upside down.
    [[nodiscard]] static float uprightOf(const DrivenVehicle& aircraft) {
        return rotate(aircraft.place().m_body.rotation, UP).y;
    }

    [[nodiscard]] static Vec3 headingOf(const DrivenVehicle& aircraft) {
        return rotate(aircraft.place().m_body.rotation, Vec3{0.0f, 0.0f, 1.0f});
    }

    inline static std::unique_ptr<Rhi::RenderDeviceInterface> s_device;

    std::unique_ptr<Render::ForwardRenderer> m_renderer;
    std::unique_ptr<Render::SceneGraph> m_scene;
    std::unique_ptr<VehicleKit> m_kit;
    std::unique_ptr<Vehicle> m_vehicle;
    std::unique_ptr<Physics::PhysicsWorld> m_world;
    Water::Lake m_lake{CALM};
};

/// The usual aircraft of every style between `first` and `end`.
std::vector<SampleRecipe> usualBetween(BodyStyle first, BodyStyle end) {
    std::vector<SampleRecipe> samples;
    for (const SampleRecipe& sample : Vehicles::TestSupport::stylesBetween(first, end)) {
        if (sample.m_name.starts_with("Usual")) {
            samples.push_back(sample);
        }
    }
    return samples;
}

std::vector<SampleRecipe> usualAircraft() {
    return usualBetween(BodyStyle::LIGHT_HELICOPTER, BodyStyle::COUNT);
}

std::vector<SampleRecipe> usualPlanes() {
    return usualBetween(BodyStyle::AIRLINER, BodyStyle::COUNT);
}

std::vector<SampleRecipe> usualHelicopters() {
    return usualBetween(BodyStyle::LIGHT_HELICOPTER, BodyStyle::AIRLINER);
}

class EveryAircraftFlightTest : public FlightIntegrationTest, public testing::WithParamInterface<SampleRecipe> {};
class UsualAircraftFlightTest : public FlightIntegrationTest, public testing::WithParamInterface<SampleRecipe> {};
class UsualPlaneFlightTest : public FlightIntegrationTest, public testing::WithParamInterface<SampleRecipe> {};
class UsualHelicopterFlightTest : public FlightIntegrationTest, public testing::WithParamInterface<SampleRecipe> {};

TEST_P(EveryAircraftFlightTest, StandsStillWhereItIsPut) {
    const std::unique_ptr<DrivenVehicle> aircraft = parked(GetParam().m_recipe);

    EXPECT_EQ(run(*aircraft, 4 * SECOND), 0u);

    EXPECT_LT(length(aircraft->place().m_body.translation), 0.06f);
    EXPECT_GT(uprightOf(*aircraft), std::cos(0.03f));
    EXPECT_LT(length(aircraft->velocity()), 0.05f);
    EXPECT_FLOAT_EQ(aircraft->place().m_aircraft.m_fold, 0.0f);
}

TEST_P(EveryAircraftFlightTest, ClimbsAndThenKeepsItsHeight) {
    const std::unique_ptr<DrivenVehicle> aircraft = flown(GetParam().m_recipe, 60.0f);
    const float before = aircraft->place().m_body.translation.y;

    EXPECT_EQ(run(*aircraft, 20 * SECOND), 0u);

    EXPECT_NEAR(aircraft->place().m_body.translation.y, before, 6.0f);
    EXPECT_GT(uprightOf(*aircraft), 0.9f);
    EXPECT_FLOAT_EQ(aircraft->engine().m_damage, 0.0f);
}

INSTANTIATE_TEST_SUITE_P(
    Styles,
    EveryAircraftFlightTest,
    testing::ValuesIn(everyAircraft()),
    Vehicles::TestSupport::nameOf);

TEST_P(UsualAircraftFlightTest, ComesDownInOnePiece) {
    const std::unique_ptr<DrivenVehicle> aircraft = flown(GetParam().m_recipe, 60.0f);
    PartSet torn = 0;

    for (int second = 0; second < 150 && (aircraft->height() > 0.3f || aircraft->speed() > 1.0f); ++second) {
        const bool isHelicopter = Vehicles::isHelicopter(GetParam().m_recipe.m_body);
        const float throttle = isHelicopter || aircraft->speed() < 1.0f ? 0.0f : -1.0f;
        torn |= run(*aircraft, SECOND, {.m_throttle = throttle, .m_climb = -1.0f});
    }

    EXPECT_LT(aircraft->height(), 0.3f);
    EXPECT_LT(std::abs(aircraft->speed()), 1.0f);
    EXPECT_EQ(torn, 0u);
    EXPECT_GT(uprightOf(*aircraft), std::cos(0.05f));
    EXPECT_FALSE(m_vehicle->damage().dents().isDented());
}

TEST_P(UsualAircraftFlightTest, GoesOnFromWhereItIsMoved) {
    const std::unique_ptr<DrivenVehicle> aircraft = flown(GetParam().m_recipe, 60.0f);
    const Vec3 place = aircraft->place().m_body.translation;
    const Vec3 velocity = aircraft->velocity();

    aircraft->move({-9000.0f, 0.0f, 4000.0f});

    EXPECT_LT(length(aircraft->placeAt(0.5f).m_body.translation - place - Vec3{-9000.0f, 0.0f, 4000.0f}), 6.0f);
    run(*aircraft, 1);
    EXPECT_LT(length(aircraft->velocity() - velocity), 0.5f);
    EXPECT_LT(length(aircraft->place().m_body.translation - place - Vec3{-9000.0f, 0.0f, 4000.0f}), 6.0f);
}

TEST_P(UsualAircraftFlightTest, ComesDownWhenItsEngineIsDoneFor) {
    const std::unique_ptr<DrivenVehicle> aircraft = flown(GetParam().m_recipe, 60.0f);

    m_vehicle->wearEngine(1.0f);
    run(*aircraft, 90 * SECOND, RISE);

    EXPECT_LT(aircraft->height(), 2.0f);
    EXPECT_FLOAT_EQ(aircraft->engineRpm(), 0.0f);
}

INSTANTIATE_TEST_SUITE_P(
    Styles,
    UsualAircraftFlightTest,
    testing::ValuesIn(usualAircraft()),
    Vehicles::TestSupport::nameOf);

TEST_P(UsualPlaneFlightTest, TakesOffWithNothingButAnOpenThrottle) {
    const std::unique_ptr<DrivenVehicle> plane = parked(GetParam().m_recipe);

    run(*plane, 45 * SECOND, OPEN);

    EXPECT_GT(plane->height(), 10.0f);
}

TEST_P(UsualPlaneFlightTest, StaysOnTheGroundWhileItIsSlow) {
    const std::unique_ptr<DrivenVehicle> plane = parked(GetParam().m_recipe);

    run(*plane, 5 * SECOND, RISE);

    EXPECT_GT(plane->speed(), 3.0f);
    EXPECT_LT(plane->height(), 1.0f);
}

TEST_P(UsualPlaneFlightTest, TurnsTheWayItIsSteered) {
    for (const float side : {1.0f, -1.0f}) {
        const std::unique_ptr<DrivenVehicle> plane = flown(GetParam().m_recipe, 100.0f);
        const Vec3 before = headingOf(*plane);
        const float height = plane->height();

        run(*plane, 5 * SECOND, {.m_steer = side});

        EXPECT_GT(side * cross(before, headingOf(*plane)).y, 0.12f);
        EXPECT_NEAR(plane->height(), height, 8.0f);
    }
}

TEST_P(UsualPlaneFlightTest, IsAsFastInLevelFlightAsItsSetupSays) {
    const std::unique_ptr<DrivenVehicle> plane = flown(GetParam().m_recipe, 60.0f);
    const float top = topSpeedOf(GetParam().m_recipe, m_vehicle->frame());

    run(*plane, 150 * SECOND, OPEN);

    EXPECT_GT(plane->speed(), 0.90f * top);
    EXPECT_LT(plane->speed(), 1.02f * top);
}

TEST_P(UsualPlaneFlightTest, SinksWithBothWingsGone) {
    const std::unique_ptr<DrivenVehicle> plane = flown(GetParam().m_recipe, 60.0f);

    m_vehicle->takeOff(Part::WING_LEFT);
    m_vehicle->takeOff(Part::WING_RIGHT);
    run(*plane, 8 * SECOND, RISE);

    EXPECT_LT(plane->height(), 5.0f);
}

TEST_P(UsualPlaneFlightTest, RollsOverWithoutOneOfItsWings) {
    const std::unique_ptr<DrivenVehicle> plane = flown(GetParam().m_recipe, 120.0f);
    m_vehicle->takeOff(Part::WING_LEFT);

    float least = 1.0f;
    float banked = 0.0f;
    for (int step = 0; step < 6 * SECOND; ++step) {
        run(*plane, 1);
        const float upright = uprightOf(*plane);
        if (upright < least) {
            least = upright;
            banked = rotate(plane->place().m_body.rotation, Vec3{1.0f, 0.0f, 0.0f}).y;
        }
    }

    EXPECT_LT(least, 0.8f);
    EXPECT_NE(banked, 0.0f);
}

INSTANTIATE_TEST_SUITE_P(Styles, UsualPlaneFlightTest, testing::ValuesIn(usualPlanes()), Vehicles::TestSupport::nameOf);

TEST_P(UsualHelicopterFlightTest, HoversOverASpot) {
    const std::unique_ptr<DrivenVehicle> helicopter = flown(GetParam().m_recipe, 20.0f);
    const Vec3 before = helicopter->place().m_body.translation;

    run(*helicopter, 10 * SECOND);

    EXPECT_LT(length(helicopter->place().m_body.translation - before), 0.5f);
    EXPECT_TRUE(helicopter->place().m_aircraft.m_rotor.m_isFast);
}

TEST_P(UsualHelicopterFlightTest, FliesTheWayItsPilotLeansIt) {
    const auto wayOf = [&](const Controls& controls) {
        const std::unique_ptr<DrivenVehicle> helicopter = flown(GetParam().m_recipe, 20.0f);
        const Vec3 before = helicopter->place().m_body.translation;
        run(*helicopter, 5 * SECOND, controls);
        return helicopter->place().m_body.translation - before;
    };

    EXPECT_GT(wayOf({.m_throttle = 1.0f}).z, 20.0f);
    EXPECT_LT(wayOf({.m_throttle = -1.0f}).z, -8.0f);
    EXPECT_GT(wayOf({.m_slide = 1.0f}).x, 8.0f);
    EXPECT_LT(wayOf({.m_slide = -1.0f}).x, -8.0f);
}

TEST_P(UsualHelicopterFlightTest, NearsItsTopSpeed) {
    const std::unique_ptr<DrivenVehicle> helicopter = flown(GetParam().m_recipe, 20.0f);
    const float top = topSpeedOf(GetParam().m_recipe, m_vehicle->frame());

    run(*helicopter, 40 * SECOND, OPEN);

    EXPECT_GT(helicopter->speed(), 0.90f * top);
    EXPECT_LT(helicopter->speed(), 1.02f * top);
}

TEST_P(UsualHelicopterFlightTest, TurnsTheWayItIsSteeredOverASpot) {
    for (const float side : {1.0f, -1.0f}) {
        const std::unique_ptr<DrivenVehicle> helicopter = flown(GetParam().m_recipe, 20.0f);
        const Vec3 before = headingOf(*helicopter);

        run(*helicopter, SECOND, {.m_steer = side});

        EXPECT_GT(side * cross(before, headingOf(*helicopter)).y, 0.3f);
    }
}

TEST_P(UsualHelicopterFlightTest, SpinsWithoutItsTailRotor) {
    const std::unique_ptr<DrivenVehicle> helicopter = flown(GetParam().m_recipe, 60.0f);
    const auto spinOf = [&] { return m_world->angularVelocity(helicopter->body()).value_or(Vec3{}).y; };
    EXPECT_LT(std::abs(spinOf()), 0.05f);

    m_vehicle->takeOff(Part::TAIL_ROTOR);
    run(*helicopter, 3 * SECOND);

    EXPECT_GT(std::abs(spinOf()), 1.0f);
}

TEST_P(UsualHelicopterFlightTest, BreaksItsBladesOnAWallAndFalls) {
    const std::unique_ptr<DrivenVehicle> helicopter = flown(GetParam().m_recipe, 15.0f);
    buildWall(60.0f, 80.0f);

    const PartSet torn = run(*helicopter, 15 * SECOND, OPEN);

    EXPECT_NE(torn & setOf(Part::ROTOR_BLADES), 0u);
    EXPECT_LT(helicopter->height(), 3.0f);
}

TEST_P(UsualHelicopterFlightTest, LeansIntoCurvesAndFliesWhereItsNosePoints) {
    const std::unique_ptr<DrivenVehicle> helicopter = flown(GetParam().m_recipe, 40.0f);
    run(*helicopter, 15 * SECOND, OPEN);
    const float height = helicopter->height();

    run(*helicopter, 6 * SECOND, {.m_throttle = 1.0f, .m_steer = 1.0f});

    const Vec3 velocity = helicopter->velocity();
    const Vec3 nose = headingOf(*helicopter);
    EXPECT_GT(nose.x, 0.3f);
    EXPECT_GT(dot(normalize(velocity), nose), std::cos(0.5f));
    EXPECT_LT(rotate(helicopter->place().m_body.rotation, Vec3{1.0f, 0.0f, 0.0f}).y, -0.2f);
    EXPECT_NEAR(helicopter->height(), height, 6.0f);
}

TEST_P(UsualHelicopterFlightTest, HoversOnAfterItIsLaunchedInTheAir) {
    const std::unique_ptr<DrivenVehicle> helicopter = parked(GetParam().m_recipe);
    helicopter->reset({.translation = {0.0f, 12.0f, 0.0f}});
    helicopter->launch(15.0f);
    EXPECT_NEAR(helicopter->velocity().z, 15.0f, 0.5f);

    float lowest = 12.0f;
    for (int second = 0; second < 6; ++second) {
        run(*helicopter, SECOND);
        lowest = std::min(lowest, helicopter->height());
    }

    EXPECT_GT(lowest, 9.0f);
    EXPECT_GT(uprightOf(*helicopter), 0.95f);
}

INSTANTIATE_TEST_SUITE_P(
    Styles,
    UsualHelicopterFlightTest,
    testing::ValuesIn(usualHelicopters()),
    Vehicles::TestSupport::nameOf);

TEST_F(FlightIntegrationTest, FoldsItsUndercarriageUntilItLands) {
    const std::unique_ptr<DrivenVehicle> plane = flown(usual(BodyStyle::AIRLINER), 80.0f);
    EXPECT_FLOAT_EQ(plane->place().m_aircraft.m_fold, 1.0f);

    float least = 1.0f;
    for (int second = 0; second < 40 && plane->height() > 0.3f; ++second) {
        run(*plane, SECOND, {.m_throttle = -1.0f, .m_climb = -1.0f});
        least = std::min(least, plane->place().m_aircraft.m_fold);
    }

    EXPECT_FLOAT_EQ(least, 0.0f);
}

TEST_F(FlightIntegrationTest, HasItsFlapsOutOnlyWhileItIsSlow) {
    const std::unique_ptr<DrivenVehicle> plane = parked(usual(BodyStyle::AIRLINER));
    EXPECT_FLOAT_EQ(plane->place().m_aircraft.m_flaps, 0.0f);

    run(*plane, 10 * SECOND, OPEN);
    EXPECT_FLOAT_EQ(plane->place().m_aircraft.m_flaps, 1.0f);

    run(*plane, 90 * SECOND, OPEN);
    EXPECT_FLOAT_EQ(plane->place().m_aircraft.m_flaps, 0.0f);
}

TEST_F(FlightIntegrationTest, SteersAndBrakesOnTheGround) {
    const std::unique_ptr<DrivenVehicle> plane = parked(usual(BodyStyle::REGIONAL_AIRLINER));
    run(*plane, 6 * SECOND, OPEN);
    run(*plane, 4 * SECOND, {.m_steer = 1.0f});
    EXPECT_GT(headingOf(*plane).x, 0.2f);

    run(*plane, 15 * SECOND, {.m_throttle = -1.0f, .m_brake = 1.0f});

    EXPECT_LT(plane->speed(), 0.5f);
    EXPECT_GT(uprightOf(*plane), std::cos(0.03f));
}

TEST_F(FlightIntegrationTest, IsPushedBackwardsFromAGate) {
    const std::unique_ptr<DrivenVehicle> plane = parked(usual(BodyStyle::AIRLINER));

    run(*plane, 10 * SECOND, {.m_throttle = -1.0f});

    EXPECT_LT(plane->speed(), -1.0f);
    EXPECT_GT(plane->speed(), -3.0f);
}

TEST_F(FlightIntegrationTest, YawsTowardsAPropellerThatIsGone) {
    const std::unique_ptr<DrivenVehicle> plane = parked(usual(BodyStyle::REGIONAL_AIRLINER));
    m_vehicle->takeOff(Part::PROPELLER_RIGHT);

    run(*plane, 8 * SECOND, OPEN);

    EXPECT_LT(headingOf(*plane).x, -0.001f);
}

TEST_F(FlightIntegrationTest, LosesItsWingsInACrashAtFullSpeedOnly) {
    const auto crash = [&](float speed) {
        const std::unique_ptr<DrivenVehicle> plane = parked(usual(BodyStyle::AIRLINER));
        buildWall(40.0f, 20.0f);
        plane->launch(speed);
        return run(*plane, 4 * SECOND);
    };
    const PartSet wings = setOf(Part::WING_LEFT) | setOf(Part::WING_RIGHT);

    EXPECT_EQ(crash(12.0f) & wings, 0u);
    EXPECT_EQ(crash(60.0f) & wings, wings);
}

TEST_F(FlightIntegrationTest, ASeaplaneNeedsALake) {
    m_world = Physics::PhysicsWorld::create({.m_maxBodies = 32});
    for (const BodyStyle style : {BodyStyle::FLOATPLANE, BodyStyle::FLYING_BOAT}) {
        ASSERT_TRUE(m_vehicle->show(usual(style)));
        EXPECT_EQ(DrivenVehicle::create(*m_world, *m_vehicle, {}), nullptr);
    }
}

TEST_F(FlightIntegrationTest, SeaplanesTakeOffFromWavesWithoutTippingOver) {
    for (const BodyStyle style : {BodyStyle::FLOATPLANE, BodyStyle::FLYING_BOAT}) {
        const std::unique_ptr<DrivenVehicle> plane = parked(usual(style), WINDY);
        float least = 1.0f;
        PartSet torn = 0;
        for (int second = 0; second < 40; ++second) {
            torn |= run(*plane, SECOND, second < 20 ? OPEN : RISE);
            least = std::min(least, uprightOf(*plane));
        }
        EXPECT_GT(plane->height(), 10.0f);
        EXPECT_GT(least, 0.85f);
        EXPECT_EQ(torn, 0u);
    }
}

TEST_F(FlightIntegrationTest, SteersOnTheWater) {
    const std::unique_ptr<DrivenVehicle> plane = parked(usual(BodyStyle::FLOATPLANE));
    run(*plane, 3 * SECOND, OPEN);

    run(*plane, 4 * SECOND, {.m_steer = -1.0f});

    EXPECT_LT(headingOf(*plane).x, -0.2f);
}

TEST_F(FlightIntegrationTest, StandsUpAgainAfterItLayOnItsBack) {
    const std::unique_ptr<DrivenVehicle> helicopter = parked(usual(BodyStyle::LIGHT_HELICOPTER));
    const Quat over = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, std::numbers::pi_v<float>);
    ASSERT_TRUE(m_world->setTransform(helicopter->body(), {0.0f, 4.0f, 0.0f}, over));
    run(*helicopter, 5 * SECOND);
    EXPECT_TRUE(helicopter->isDown());

    run(*helicopter, 4 * SECOND, OPEN);

    EXPECT_FALSE(helicopter->isDown());
    EXPECT_GT(uprightOf(*helicopter), 0.8f);
}

TEST_F(FlightIntegrationTest, StartsAfreshAfterAReset) {
    const std::unique_ptr<DrivenVehicle> plane = flown(usual(BodyStyle::FIGHTER), 100.0f);

    plane->reset({});
    run(*plane, 2 * SECOND);

    EXPECT_LT(length(plane->place().m_body.translation), 0.06f);
    EXPECT_FLOAT_EQ(plane->place().m_aircraft.m_fold, 0.0f);
    EXPECT_LT(plane->height(), 0.1f);
}

TEST_F(FlightIntegrationTest, KeepsItsThrottleWhereItsPilotLeavesIt) {
    const std::unique_ptr<DrivenVehicle> plane = parked(usual(BodyStyle::AIRLINER));
    EXPECT_FLOAT_EQ(plane->throttle(), 0.0f);

    run(*plane, SECOND, OPEN);
    const float left = plane->throttle();
    EXPECT_GT(left, 0.3f);
    EXPECT_LT(left, 0.9f);

    run(*plane, 3 * SECOND);
    EXPECT_FLOAT_EQ(plane->throttle(), left);

    run(*plane, 5 * SECOND, OPEN);
    EXPECT_FLOAT_EQ(plane->throttle(), 1.0f);

    run(*plane, 5 * SECOND, {.m_throttle = -1.0f});
    EXPECT_FLOAT_EQ(plane->throttle(), 0.0f);
}

TEST_F(FlightIntegrationTest, ClimbsNoHigherThanTheCountryIsDrawnFor) {
    constexpr float CEILING = 3000.0f;
    for (const BodyStyle style : {BodyStyle::FIGHTER, BodyStyle::LIGHT_HELICOPTER}) {
        const std::unique_ptr<DrivenVehicle> aircraft = flown(usual(style), 30.0f);
        aircraft->move({0.0f, CEILING - 600.0f - aircraft->height(), -aircraft->place().m_body.translation.z});

        run(*aircraft, (isHelicopter(style) ? 80 : 35) * SECOND, RISE);

        EXPECT_GT(aircraft->height(), CEILING - 60.0f);
        EXPECT_LT(aircraft->height(), CEILING + 60.0f);
    }
}

}  // namespace
}  // namespace MakersDozen::Driving
