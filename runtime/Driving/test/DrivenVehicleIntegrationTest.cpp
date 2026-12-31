#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/RhiVulkan/VulkanContext.h"
#include "MakersDozen/Driving/Course.h"
#include "MakersDozen/Driving/DrivenVehicle.h"
#include "MakersDozen/Driving/DrivingSetup.h"
#include "MakersDozen/Vehicles/VehicleKit.h"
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
using Vehicles::TestSupport::everyCycle;
using Vehicles::TestSupport::everyStyleWithWheels;
using Vehicles::TestSupport::SampleRecipe;
using Vehicles::TestSupport::usual;

constexpr float STEP = 1.0f / 60.0f;
constexpr int SECOND = 60;
constexpr float BUMPER_HEIGHT = 0.5f;
constexpr std::uint8_t VEHICLES = 1;
constexpr std::uint8_t LOOSE = 2;
constexpr DrivingSettings SETTINGS{.m_layer = VEHICLES, .m_looseLayer = LOOSE};

constexpr PartSet LEFT_MIRROR = setOf(Part::MIRROR_LEFT);
constexpr PartSet RIGHT_MIRROR = setOf(Part::MIRROR_RIGHT);

/// Drives vehicles over a level road with walls. They need a device to be drawn with: the tests are skipped without.
class DrivenVehicleIntegrationTest : public testing::Test {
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
        m_vehicle = m_kit->vehicle(usual(BodyStyle::SALOON));
        ASSERT_NE(m_vehicle, nullptr);
        m_world = Physics::PhysicsWorld::create({.m_maxBodies = 32});
        ASSERT_NE(m_world, nullptr);
        addBox({0.0f, -1.0f, 0.0f}, {400.0f, 1.0f, 400.0f});
    }

    void addBox(const Vec3& middle, const Vec3& half) {
        ASSERT_TRUE(m_world
                        ->createBody(
                            {.m_shape = Physics::Shape::box(half).value(),
                             .m_motion = Physics::MotionType::STATIC,
                             .m_position = middle,
                             .m_friction = 1.0f})
                        .has_value());
    }

    Physics::BodyId addPost(const Vec3& middle) {
        return m_world
            ->createBody(
                {.m_shape = Physics::Shape::box({0.06f, 1.3f, 0.06f}).value(),
                 .m_motion = Physics::MotionType::STATIC,
                 .m_position = middle})
            .value_or(Physics::BodyId{});
    }

    /// Where something is in the way of the left mirror, but not of the body.
    [[nodiscard]] float besideTheDoors() const {
        return m_vehicle->boundsOf(Part::MIRROR_LEFT).max.x;
    }

    /// Puts up a wall across the road, `ahead` metres from the middle of a vehicle at the origin.
    void addWall(float ahead) {
        addBox({0.0f, 1.5f, ahead + 0.5f}, {6.0f, 1.5f, 0.5f});
    }

    [[nodiscard]] std::unique_ptr<DrivenVehicle>
    driven(Vehicle& vehicle, const Transform& place = {}, const DrivingSettings& settings = SETTINGS) {
        std::unique_ptr<DrivenVehicle> made = DrivenVehicle::create(*m_world, vehicle, place, settings);
        EXPECT_NE(made, nullptr);
        return made;
    }

    void push(const DrivenVehicle& vehicle, float speed) {
        m_world->setLinearVelocity(vehicle.body(), {0.0f, 0.0f, speed});
    }

    /// Steps the world; the result has the bits of the parts that came off.
    PartSet run(DrivenVehicle& vehicle, int steps, const Controls& controls = {}) {
        PartSet torn = 0;
        for (int step = 0; step < steps; ++step) {
            vehicle.drive(controls, STEP);
            EXPECT_TRUE(m_world->step(STEP));
            torn |= vehicle.advance(STEP);
        }
        return torn;
    }

    /// 1 for level and 0 for on its side.
    [[nodiscard]] static float uprightOf(const DrivenVehicle& vehicle) {
        return rotate(vehicle.place().m_body.rotation, Vec3{0.0f, 1.0f, 0.0f}).y;
    }

    [[nodiscard]] static float dentAtTheNose(const Vehicle& vehicle) {
        const Vehicles::VehicleFrame& frame = vehicle.frame();
        return length(vehicle.damage().dents().at({0.0f, BUMPER_HEIGHT, frame.m_nose}).m_shift);
    }

    inline static std::unique_ptr<Rhi::RenderDeviceInterface> s_device;

    std::unique_ptr<Render::ForwardRenderer> m_renderer;
    std::unique_ptr<Render::SceneGraph> m_scene;
    std::unique_ptr<VehicleKit> m_kit;
    std::unique_ptr<Vehicle> m_vehicle;
    std::unique_ptr<Physics::PhysicsWorld> m_world;
};

TEST_F(DrivenVehicleIntegrationTest, StandsOnTheRoad) {
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle, {.translation = {4.0f, 0.0f, -9.0f}});
    run(*car, 2 * SECOND);
    const Vehicles::VehiclePlace& place = car->place();
    EXPECT_NEAR(place.m_body.translation.x, 4.0f, 0.05f);
    EXPECT_NEAR(place.m_body.translation.z, -9.0f, 0.05f);
    const Vehicles::VehicleFrame& frame = m_vehicle->frame();
    for (std::size_t axle = 0; axle < frame.m_axleCount; ++axle) {
        for (const bool isLeft : {true, false}) {
            const Vec3 middle = place.m_wheels[Vehicles::wheelIndex(axle, isLeft)].m_middle;
            const Vec3 built = frame.wheelMiddle(axle, isLeft);
            EXPECT_NEAR(middle.x, built.x, 0.01f);
            EXPECT_NEAR(middle.z, built.z, 0.01f);
            EXPECT_NEAR(place.m_body.translation.y + middle.y, frame.frontAxle().m_wheelRadius, 0.01f);
        }
    }
    EXPECT_NEAR(car->speed(), 0.0f, 0.01f);
}

TEST_F(DrivenVehicleIntegrationTest, FallsAsleepWhereItStands) {
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    run(*car, 10 * SECOND);
    EXPECT_EQ(m_world->isActive(car->body()), false);
}

TEST_F(DrivenVehicleIntegrationTest, ItsWheelsRollAsFarAsItDrives) {
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    run(*car, SECOND);
    push(*car, 4.0f);
    run(*car, SECOND / 6);
    const float from = car->place().m_body.translation.z;
    const float before = car->place().m_wheels[0].m_roll;
    run(*car, SECOND / 4);
    const float travelled = car->place().m_body.translation.z - from;
    const float turn = 2.0f * std::numbers::pi_v<float>;
    const float rolled = std::fmod(car->place().m_wheels[0].m_roll - before + turn, turn);
    EXPECT_NEAR(rolled * m_vehicle->frame().frontAxle().m_wheelRadius, travelled, 0.05f * travelled);
}

TEST_F(DrivenVehicleIntegrationTest, SteersToTheLeft) {
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    run(*car, 4 * SECOND, {.m_throttle = 0.5f, .m_steer = 1.0f});
    EXPECT_GT(car->place().m_body.translation.x, 1.0f);
    EXPECT_GT(car->place().m_wheels[0].m_steer, 0.1f);
}

TEST_F(DrivenVehicleIntegrationTest, SteersLessTheFasterItGoes) {
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    run(*car, SECOND, {.m_steer = 1.0f});
    const float standing = car->place().m_wheels[0].m_steer;
    run(*car, SECOND);
    push(*car, 35.0f);
    run(*car, SECOND / 2, {.m_steer = 1.0f});
    EXPECT_LT(car->place().m_wheels[0].m_steer, 0.4f * standing);
    EXPECT_GT(car->place().m_wheels[0].m_steer, 0.0f);
}

TEST_F(DrivenVehicleIntegrationTest, TheAirSlowsItMoreTheFasterItGoes) {
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    run(*car, SECOND);
    const auto lostFrom = [&](float speed) {
        push(*car, speed);
        run(*car, 1);
        m_world->setLinearVelocity(car->body(), {0.0f, 0.0f, speed});
        run(*car, 1);
        return speed - m_world->linearVelocity(car->body()).value_or(Vec3{}).z;
    };
    EXPECT_GT(lostFrom(60.0f), lostFrom(20.0f) + 0.01f);
}

TEST_F(DrivenVehicleIntegrationTest, DentsItsNoseAtAWall) {
    addWall(8.0f);
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    run(*car, SECOND);
    ASSERT_FALSE(m_vehicle->damage().dents().isDented());
    push(*car, 12.0f);
    run(*car, 2 * SECOND);
    EXPECT_GT(dentAtTheNose(*m_vehicle), 0.05f);
    const Vec3 tail{0.0f, BUMPER_HEIGHT, m_vehicle->frame().m_tail};
    EXPECT_LT(length(m_vehicle->damage().dents().at(tail).m_shift), 0.01f);
}

TEST_F(DrivenVehicleIntegrationTest, ComesToRestUndamagedWhenItIsToldTo) {
    addWall(8.0f);
    const std::unique_ptr<DrivenVehicle> car =
        driven(*m_vehicle, {}, {.m_layer = VEHICLES, .m_looseLayer = LOOSE, .m_damage = 0.0f});
    run(*car, SECOND);
    push(*car, 25.0f);
    EXPECT_EQ(run(*car, 2 * SECOND), 0U);
    EXPECT_FALSE(m_vehicle->damage().dents().isDented());
}

TEST_F(DrivenVehicleIntegrationTest, DentsBothVehiclesOfACrash) {
    const std::unique_ptr<Vehicle> parked = m_kit->vehicle(usual(BodyStyle::SALOON));
    ASSERT_NE(parked, nullptr);
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    const std::unique_ptr<DrivenVehicle> other = driven(
        *parked,
        {.translation = {0.0f, 0.0f, 9.0f},
         .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, std::numbers::pi_v<float>)});
    push(*car, 20.0f);
    for (int step = 0; step < SECOND; ++step) {
        ASSERT_TRUE(m_world->step(STEP));
        car->advance(STEP);
        other->advance(STEP);
    }
    EXPECT_GT(dentAtTheNose(*m_vehicle), 0.05f);
    EXPECT_NEAR(dentAtTheNose(*parked), dentAtTheNose(*m_vehicle), 0.5f * dentAtTheNose(*m_vehicle));
}

TEST_F(DrivenVehicleIntegrationTest, AHardCrashTearsPartsOffThatFallToTheRoad) {
    addWall(8.0f);
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    run(*car, SECOND);
    const std::uint32_t whole = m_world->bodyCount();
    push(*car, 30.0f);
    const PartSet torn = run(*car, 3 * SECOND);
    EXPECT_NE(torn & setOf(Part::BUMPER_FRONT), 0U);
    EXPECT_TRUE(m_vehicle->isOff(Part::BUMPER_FRONT));
    EXPECT_EQ(m_world->bodyCount(), whole + static_cast<std::uint32_t>(std::popcount(torn)));
    const std::vector<Physics::BodyId> below = m_world->overlap(
        Physics::Shape::box({30.0f, 0.4f, 30.0f}).value(), {0.0f, 0.4f, 0.0f}, {}, {.m_layers = 1U << LOOSE});
    EXPECT_EQ(below.size(), static_cast<std::size_t>(std::popcount(torn)));
}

TEST_F(DrivenVehicleIntegrationTest, VehiclesDriveThroughPartsThatCameOff) {
    ASSERT_TRUE(m_world->layersCollide(VEHICLES, LOOSE));
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    EXPECT_FALSE(m_world->layersCollide(VEHICLES, LOOSE));
    EXPECT_TRUE(m_world->layersCollide(VEHICLES, VEHICLES));
}

TEST_F(DrivenVehicleIntegrationTest, StartsAgainAsNew) {
    addWall(8.0f);
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    const std::uint32_t whole = m_world->bodyCount();
    push(*car, 30.0f);
    ASSERT_NE(run(*car, SECOND, {.m_steer = 1.0f}), 0U);
    car->reset({.translation = {-5.0f, 0.0f, 0.0f}});
    EXPECT_EQ(m_world->bodyCount(), whole);
    EXPECT_FALSE(m_vehicle->damage().dents().isDented());
    EXPECT_FALSE(m_vehicle->isOff(Part::BUMPER_FRONT));
    run(*car, 1);
    EXPECT_NEAR(car->place().m_wheels[0].m_steer, 0.0f, 0.001f);
    run(*car, SECOND);
    EXPECT_NEAR(car->place().m_body.translation.x, -5.0f, 0.05f);
    EXPECT_NEAR(car->place().m_body.translation.z, 0.0f, 0.05f);
}

TEST_F(DrivenVehicleIntegrationTest, LeavesNothingInTheWorld) {
    addWall(8.0f);
    const std::uint32_t before = m_world->bodyCount();
    std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    push(*car, 30.0f);
    ASSERT_NE(run(*car, SECOND), 0U);
    car.reset();
    EXPECT_EQ(m_world->bodyCount(), before);
}

TEST_F(DrivenVehicleIntegrationTest, HasNoMirrorsWhereItIsBuiltWithout) {
    ASSERT_TRUE(m_vehicle->show(usual(BodyStyle::BICYCLE)));
    const std::uint32_t before = m_world->bodyCount();
    const std::unique_ptr<DrivenVehicle> bicycle = driven(*m_vehicle);
    EXPECT_EQ(m_world->bodyCount(), before + 1);
    bicycle->reset({});
    EXPECT_EQ(m_world->bodyCount(), before + 1);
}

TEST_F(DrivenVehicleIntegrationTest, LosesTheMirrorThatAPostHitsAndDrivesOn) {
    constexpr std::array APPROACHES{
        std::pair{0.8f, 2.0f},
        std::pair{9.0f, 8.0f},
        std::pair{33.0f, 9.0f},
        std::pair{33.0f, 9.15f},
        std::pair{33.0f, 9.3f},
        std::pair{33.0f, 9.45f}};
    for (const auto& [speed, ahead] : APPROACHES) {
        SCOPED_TRACE(testing::Message() << speed << " m/s from " << ahead << " m");
        const Physics::BodyId post = addPost({besideTheDoors(), 1.3f, ahead});
        const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
        push(*car, speed);

        EXPECT_EQ(run(*car, 2 * SECOND + SECOND / 2), LEFT_MIRROR);

        EXPECT_TRUE(m_vehicle->isOff(Part::MIRROR_LEFT));
        EXPECT_FALSE(m_vehicle->isOff(Part::MIRROR_RIGHT));
        EXPECT_FALSE(m_vehicle->damage().dents().isDented());
        EXPECT_GT(car->velocity().z, 0.6f * speed);
        EXPECT_NEAR(car->velocity().x, 0.0f, 0.05f);
        m_world->destroyBody(post);
        m_vehicle->repair();
    }
}

TEST_F(DrivenVehicleIntegrationTest, AMirrorThatIsKnockedOffFallsToTheRoadBeforeWhatHitIt) {
    constexpr float AHEAD = 12.0f;
    addPost({besideTheDoors(), 1.3f, AHEAD});
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    push(*car, 20.0f);

    ASSERT_EQ(run(*car, 4 * SECOND), LEFT_MIRROR);

    const Physics::QueryFilter loose{.m_layers = 1U << LOOSE};
    const Physics::Shape low = Physics::Shape::box({30.0f, 0.1f, 0.5f * AHEAD}).value();
    EXPECT_EQ(m_world->overlap(low, {0.0f, 0.1f, 0.5f * AHEAD}, {}, loose).size(), 1U);
}

TEST_F(DrivenVehicleIntegrationTest, KeepsItsMirrorsWhereNothingIsInTheWay) {
    addPost({besideTheDoors() + 0.5f, 1.3f, 10.0f});
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    push(*car, 20.0f);
    EXPECT_EQ(run(*car, SECOND), 0U);
    EXPECT_EQ(run(*car, 5 * SECOND, {.m_throttle = 1.0f, .m_steer = 1.0f}), 0U);
}

TEST_F(DrivenVehicleIntegrationTest, VehiclesThatPassTooCloselyKnockOffEachOthersMirrors) {
    const std::unique_ptr<Vehicle> second = m_kit->vehicle(usual(BodyStyle::SALOON));
    ASSERT_NE(second, nullptr);
    const Quat about = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, std::numbers::pi_v<float>);
    const float apart = 2.0f * m_vehicle->boundsOf(Part::MIRROR_LEFT).max.x - 0.08f;
    for (const float ahead : {20.0f, 20.2f, 20.4f, 20.6f, 20.8f}) {
        SCOPED_TRACE(ahead);
        const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
        const std::unique_ptr<DrivenVehicle> other =
            driven(*second, {.translation = {apart, 0.0f, ahead}, .rotation = about});
        push(*car, 30.0f);
        push(*other, -30.0f);
        PartSet torn = 0;
        PartSet otherTorn = 0;
        for (int step = 0; step < SECOND; ++step) {
            ASSERT_TRUE(m_world->step(STEP));
            torn |= car->advance(STEP);
            otherTorn |= other->advance(STEP);
        }
        EXPECT_EQ(torn, LEFT_MIRROR);
        EXPECT_EQ(otherTorn, LEFT_MIRROR);
        m_vehicle->repair();
        second->repair();
    }
}

TEST_F(DrivenVehicleIntegrationTest, AParkedVehicleLosesTheMirrorThatIsHit) {
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    ASSERT_EQ(run(*car, 10 * SECOND), 0U);
    ASSERT_EQ(m_world->isActive(car->body()), false);
    const Vec3 mirror = center(m_vehicle->boundsOf(Part::MIRROR_RIGHT));
    const std::optional<Physics::BodyId> crate = m_world->createBody(
        {.m_shape = Physics::Shape::box({0.25f, 0.25f, 0.25f}).value(),
         .m_position = mirror + Vec3{-0.2f, 0.0f, -1.5f},
         .m_linearVelocity = {0.0f, 1.0f, 8.0f},
         .m_mass = 10.0f});
    ASSERT_TRUE(crate.has_value());

    EXPECT_EQ(run(*car, SECOND / 2), RIGHT_MIRROR);
}

TEST_F(DrivenVehicleIntegrationTest, AMirrorPushesWhatItHitsByItsWeight) {
    const Vec3 mirror = center(m_vehicle->boundsOf(Part::MIRROR_LEFT));
    const std::optional<Physics::BodyId> crate = m_world->createBody(
        {.m_shape = Physics::Shape::box({0.1f, 0.6f, 0.1f}).value(),
         .m_position = {mirror.x + 0.1f, 0.6f, 8.0f},
         .m_mass = 20.0f});
    ASSERT_TRUE(crate.has_value());
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    push(*car, 20.0f);

    PartSet torn = 0;
    for (int step = 0; step < SECOND && torn == 0; ++step) {
        torn = run(*car, 1);
    }

    ASSERT_EQ(torn, LEFT_MIRROR);
    const float pushed = m_world->linearVelocity(*crate).value_or(Vec3{}).z;
    EXPECT_GT(pushed, 0.3f);
    EXPECT_LT(pushed, 4.0f);
}

TEST_F(DrivenVehicleIntegrationTest, LosesItsMirrorsWhenItLiesOnItsRoof) {
    const std::unique_ptr<DrivenVehicle> car = driven(
        *m_vehicle,
        {.translation = {0.0f, 2.2f, 0.0f},
         .rotation = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, 0.8f * std::numbers::pi_v<float>)});

    const PartSet torn = run(*car, 2 * SECOND);

    EXPECT_NE(torn & (LEFT_MIRROR | RIGHT_MIRROR), 0U);
}

TEST_F(DrivenVehicleIntegrationTest, KeepsItsMirrorsWhenItTakesNoDamage) {
    addPost({besideTheDoors(), 1.3f, 8.0f});
    const std::unique_ptr<DrivenVehicle> car =
        driven(*m_vehicle, {}, {.m_layer = VEHICLES, .m_looseLayer = LOOSE, .m_damage = 0.0f});
    push(*car, 15.0f);

    EXPECT_EQ(run(*car, SECOND), 0U);

    EXPECT_FALSE(m_vehicle->isOff(Part::MIRROR_LEFT));
}

TEST_F(DrivenVehicleIntegrationTest, HasItsMirrorsBackWhenItStartsAgain) {
    addPost({besideTheDoors(), 1.3f, 8.0f});
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    const std::uint32_t whole = m_world->bodyCount();
    for (int start = 0; start < 2; ++start) {
        push(*car, 15.0f);
        EXPECT_EQ(run(*car, SECOND), LEFT_MIRROR) << start;
        car->reset({});
        EXPECT_FALSE(m_vehicle->isOff(Part::MIRROR_LEFT)) << start;
        EXPECT_EQ(m_world->bodyCount(), whole) << start;
    }
}

TEST_F(DrivenVehicleIntegrationTest, KnocksOverWhatStandsOnACourse) {
    m_world = Physics::PhysicsWorld::create({.m_maxBodies = 32});
    const std::unique_ptr<Course> course = Course::create(*m_renderer, *m_scene, *m_world);
    ASSERT_NE(course, nullptr);
    const std::array obstacles{
        Obstacle{.m_kind = ObstacleKind::BARREL, .m_position = {0.0f, 0.0f, 6.0f}},
        Obstacle{.m_kind = ObstacleKind::POST, .m_position = {5.0f, 0.0f, 6.0f}, .m_heading = 1.0f}};
    const std::uint32_t before = m_scene->entityCount();
    ASSERT_TRUE(course->setUp(obstacles));
    EXPECT_EQ(m_world->bodyCount(), 3U);
    EXPECT_EQ(m_scene->entityCount(), before + 2);
    const auto standing = [this] {
        return m_world->overlap(Physics::Shape::box({0.4f, 0.4f, 0.4f}).value(), {0.0f, 0.5f, 6.0f}, {}).size();
    };
    EXPECT_EQ(standing(), 1U);
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    push(*car, 15.0f);
    for (int step = 0; step < SECOND; ++step) {
        ASSERT_TRUE(m_world->step(STEP));
        car->advance(STEP);
        course->advance();
    }
    course->draw();
    EXPECT_EQ(standing(), 0U);
    EXPECT_GT(car->speed(), 10.0f);

    const std::uint32_t bodies = m_world->bodyCount();
    EXPECT_TRUE(course->setUp({}));
    EXPECT_EQ(m_world->bodyCount(), bodies - 2);
    EXPECT_EQ(m_scene->entityCount(), before);
}

TEST_F(DrivenVehicleIntegrationTest, LaysACourseWhereItIsTold) {
    m_world = Physics::PhysicsWorld::create({.m_maxBodies = 32});
    std::unique_ptr<Course> course = Course::create(*m_renderer, *m_scene, *m_world);
    ASSERT_NE(course, nullptr);
    const std::array ramp{Obstacle{
        .m_kind = ObstacleKind::RAMP,
        .m_position = {20.0f, 0.0f, 0.0f},
        .m_heading = 0.5f * std::numbers::pi_v<float>}};
    ASSERT_TRUE(course->setUp(ramp));
    const auto heightAt = [this](float x) {
        const std::optional<Physics::RayHit> hit = m_world->castRay({x, 5.0f, 0.0f}, {0.0f, -10.0f, 0.0f});
        return hit.has_value() ? 5.0f - 10.0f * hit->m_fraction : -1.0f;
    };
    EXPECT_NEAR(heightAt(0.0f), 0.0f, 0.001f);
    EXPECT_NEAR(heightAt(900.0f), 0.0f, 0.001f);
    EXPECT_GT(heightAt(22.0f), heightAt(18.0f) + 0.5f);
    course.reset();
    EXPECT_EQ(m_world->bodyCount(), 0U);
}

TEST_F(DrivenVehicleIntegrationTest, IsStoppedByAWallOnACourse) {
    m_world = Physics::PhysicsWorld::create({.m_maxBodies = 32});
    const std::unique_ptr<Course> course = Course::create(*m_renderer, *m_scene, *m_world);
    ASSERT_NE(course, nullptr);
    ASSERT_TRUE(course->setUp(std::array{Obstacle{.m_kind = ObstacleKind::WALL, .m_position = {0.0f, 0.0f, 8.0f}}}));
    const std::unique_ptr<DrivenVehicle> car = driven(*m_vehicle);
    push(*car, 15.0f);
    run(*car, SECOND);
    EXPECT_LT(car->place().m_body.translation.z, 8.0f);
    const Physics::Shape probe = Physics::Shape::box({0.1f, 0.1f, 0.1f}).value();
    EXPECT_EQ(m_world->overlap(probe, {2.8f, 1.0f, 8.0f}, {}).size(), 1U);
}

TEST_F(DrivenVehicleIntegrationTest, KeepsTheMarksOfShotsOnATargetThatRocks) {
    m_world = Physics::PhysicsWorld::create({.m_maxBodies = 32});
    const std::unique_ptr<Course> course = Course::create(*m_renderer, *m_scene, *m_world);
    ASSERT_NE(course, nullptr);
    ASSERT_TRUE(course->setUp(std::array{Obstacle{.m_kind = ObstacleKind::TARGET}}));
    const std::size_t before = m_scene->componentEntities<Render::MeshRenderer>().size();
    const Render::Entity target = m_scene->componentEntities<Render::MeshRenderer>().back();
    const Vec3 from{0.05f, 1.35f, 6.0f};
    const Vec3 way{0.0f, 0.0f, -10.0f};
    const std::optional<Physics::RayHit> hit = m_world->castRay(from, way);
    ASSERT_TRUE(hit.has_value());

    const std::optional<BlowHit> struck = course->strike(
        {.m_body = hit->m_body, .m_point = hit->m_point, .m_normal = hit->m_normal, .m_push = {0.0f, 0.0f, -10.0f}});
    ASSERT_TRUE(struck.has_value());
    EXPECT_EQ(struck->m_kind, ObstacleKind::TARGET);
    EXPECT_EQ(targetPoints(struck->m_place), 10);
    const std::span<const Render::Entity> shown = m_scene->componentEntities<Render::MeshRenderer>();
    ASSERT_EQ(shown.size(), before + 1);
    EXPECT_EQ(m_scene->parent(shown.back()), target);
    EXPECT_NEAR(m_scene->localTransform(shown.back())->translation.y, 1.35f, 0.001f);

    float furthest = 0.0f;
    for (int step = 0; step < 3 * SECOND; ++step) {
        ASSERT_TRUE(m_world->step(STEP));
        course->advance();
        course->draw();
        const Vec3 up = rotate(m_scene->localTransform(target)->rotation, {0.0f, 1.0f, 0.0f});
        furthest = std::max(furthest, std::acos(std::min(up.y, 1.0f)));
    }
    EXPECT_GT(furthest, 0.02f);
    EXPECT_GT(rotate(m_scene->localTransform(target)->rotation, {0.0f, 1.0f, 0.0f}).y, 0.999f);
    for (int shot = 0; shot < 100; ++shot) {
        std::ignore = course->strike({.m_mark = MarkKind::CUT, .m_body = hit->m_body, .m_point = hit->m_point});
    }
    EXPECT_LT(m_scene->componentEntities<Render::MeshRenderer>().size(), before + 60);
}

TEST_F(DrivenVehicleIntegrationTest, ShowsAShotForAMoment) {
    m_world = Physics::PhysicsWorld::create({.m_maxBodies = 32});
    const std::unique_ptr<Course> course = Course::create(*m_renderer, *m_scene, *m_world);
    ASSERT_NE(course, nullptr);
    const std::size_t before = m_scene->componentEntities<Render::MeshRenderer>().size();
    course->showShot({0.0f, 1.4f, 0.0f}, {0.0f, 1.4f, 20.0f});
    EXPECT_GT(m_scene->componentEntities<Render::MeshRenderer>().size(), before);
    course->advance();
    EXPECT_GT(m_scene->componentEntities<Render::MeshRenderer>().size(), before);
    for (int step = 0; step < SECOND / 4; ++step) {
        course->advance();
    }
    EXPECT_EQ(m_scene->componentEntities<Render::MeshRenderer>().size(), before);
}

TEST_F(DrivenVehicleIntegrationTest, ShowsObstaclesBetweenTwoSteps) {
    m_world = Physics::PhysicsWorld::create({.m_maxBodies = 32});
    const std::unique_ptr<Course> course = Course::create(*m_renderer, *m_scene, *m_world);
    ASSERT_NE(course, nullptr);
    const std::size_t before = m_scene->componentEntities<Render::MeshRenderer>().size();
    ASSERT_TRUE(course->setUp(std::array{Obstacle{.m_kind = ObstacleKind::CRATE, .m_position = {0.0f, 8.0f, 0.0f}}}));
    const std::span<const Render::Entity> shown = m_scene->componentEntities<Render::MeshRenderer>();
    ASSERT_EQ(shown.size(), before + 1);
    const Render::Entity crate = shown.back();
    const auto heightAfter = [&](float share) {
        course->draw(share);
        return m_scene->localTransform(crate)->translation.y;
    };
    for (int step = 0; step < SECOND / 2; ++step) {
        ASSERT_TRUE(m_world->step(STEP));
        course->advance();
    }
    const float higher = heightAfter(0.0f);
    const float lower = heightAfter(1.0f);
    EXPECT_GT(higher, lower + 0.05f);
    EXPECT_NEAR(heightAfter(0.5f), 0.5f * (higher + lower), 0.001f);
}

TEST_F(DrivenVehicleIntegrationTest, RollsTheWayItPointsWhenLaunched) {
    const std::unique_ptr<DrivenVehicle> car =
        driven(*m_vehicle, {.rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.5f * std::numbers::pi_v<float>)});
    car->launch(12.0f);
    EXPECT_NEAR(car->velocity().x, 12.0f, 0.01f);
    run(*car, 10);
    const float before = car->bodyAt(0.0f).translation.x;
    const float after = car->bodyAt(1.0f).translation.x;
    EXPECT_NEAR(after - before, 12.0f * STEP, 0.1f * STEP * 12.0f);
    EXPECT_NEAR(car->bodyAt(0.5f).translation.x, 0.5f * (before + after), 0.001f);
}

TEST_F(DrivenVehicleIntegrationTest, EveryStyleGoesAsFastAsItsTopSpeedAndNoFaster) {
    addBox({0.0f, -1.0f, 4000.0f}, {4000.0f, 1.0f, 4400.0f});
    for (const SampleRecipe& sample : everyStyleWithWheels()) {
        ASSERT_TRUE(m_vehicle->show(sample.m_recipe));
        const float fastest = topSpeedOf(sample.m_recipe, m_vehicle->frame());
        const std::unique_ptr<DrivenVehicle> driven = this->driven(*m_vehicle);

        run(*driven, 85 * SECOND, {.m_throttle = 1.0f});

        EXPECT_NEAR(driven->speed(), fastest, 0.05f * fastest) << sample.m_name;
    }
}

TEST_F(DrivenVehicleIntegrationTest, EveryCyclePullsAwayAndStopsWithoutFalling) {
    for (const SampleRecipe& sample : everyCycle()) {
        SCOPED_TRACE(sample.m_name);
        ASSERT_TRUE(m_vehicle->show(sample.m_recipe));
        const std::unique_ptr<DrivenVehicle> cycle = driven(*m_vehicle);
        run(*cycle, SECOND);
        EXPECT_NEAR(cycle->place().m_body.translation.y, 0.0f, 0.02f);

        run(*cycle, 5 * SECOND, {.m_throttle = 1.0f});
        EXPECT_GT(cycle->speed(), 3.5f);
        EXPECT_NEAR(cycle->place().m_body.translation.x, 0.0f, 1.5f);

        run(*cycle, 7 * SECOND, {.m_throttle = -1.0f});
        EXPECT_LT(cycle->speed(), 0.0f);
        EXPECT_FALSE(cycle->isDown());
        EXPECT_GT(uprightOf(*cycle), 0.99f);
    }
}

TEST_F(DrivenVehicleIntegrationTest, WhatHasTwoWheelsLeansIntoATurn) {
    constexpr float FAST = 10.0f;
    for (const SampleRecipe& sample : everyCycle()) {
        SCOPED_TRACE(sample.m_name);
        ASSERT_TRUE(m_vehicle->show(sample.m_recipe));
        const std::unique_ptr<DrivenVehicle> cycle = driven(*m_vehicle);
        run(*cycle, SECOND);
        cycle->launch(FAST);
        run(*cycle, 2 * SECOND, {.m_throttle = 0.3f, .m_steer = 1.0f});

        const bool leans = m_vehicle->frame().frontAxle().m_isSingle;
        const Quat turned = cycle->place().m_body.rotation;
        const float lean = std::asin(rotate(turned, Vec3{-1.0f, 0.0f, 0.0f}).y);
        EXPECT_LT(rotate(turned, Vec3{0.0f, 0.0f, 1.0f}).z, 0.5f);
        EXPECT_FALSE(cycle->isDown());
        EXPECT_TRUE(leans ? std::abs(lean) > 0.35f && std::abs(lean) < 0.95f : std::abs(lean) < 0.15f) << lean;
    }
}

TEST_F(DrivenVehicleIntegrationTest, WhatHasTwoWheelsFallsAtAWallAndIsPickedUp) {
    addWall(20.0f);
    for (std::size_t style = static_cast<std::size_t>(BodyStyle::SCOOTER);
         style < static_cast<std::size_t>(BodyStyle::ROWING_BOAT);
         ++style) {
        SCOPED_TRACE(style);
        ASSERT_TRUE(m_vehicle->show(usual(static_cast<BodyStyle>(style))));
        const bool falls = m_vehicle->frame().frontAxle().m_isSingle;
        const std::unique_ptr<DrivenVehicle> cycle = driven(*m_vehicle);
        run(*cycle, SECOND / 2);
        cycle->launch(14.0f);
        run(*cycle, 4 * SECOND);

        EXPECT_EQ(cycle->isDown(), falls);
        EXPECT_EQ(uprightOf(*cycle) < 0.6f, falls);
        run(*cycle, SECOND / 2, {.m_throttle = -1.0f});
        EXPECT_FALSE(cycle->isDown());
        run(*cycle, SECOND);
        EXPECT_GT(uprightOf(*cycle), 0.99f);
        EXPECT_NEAR(cycle->place().m_body.translation.y, 0.0f, 0.05f);
    }
}

TEST_F(DrivenVehicleIntegrationTest, StaysDownUntilItIsRiddenOn) {
    addWall(5.0f);
    ASSERT_TRUE(m_vehicle->show(usual(BodyStyle::DIRT_BIKE)));
    const std::unique_ptr<DrivenVehicle> bike = driven(*m_vehicle);
    run(*bike, SECOND / 2);
    push(*bike, 8.0f);
    run(*bike, 8 * SECOND);
    EXPECT_TRUE(bike->isDown());

    bike->reset({});
    EXPECT_FALSE(bike->isDown());
}

TEST_F(DrivenVehicleIntegrationTest, GoesBackwardsNoFasterThanOnesOnTheRoad) {
    const auto fastestBackwards = [&](BodyStyle style) {
        EXPECT_TRUE(m_vehicle->show(usual(style)));
        const std::unique_ptr<DrivenVehicle> vehicle = driven(*m_vehicle);
        run(*vehicle, SECOND / 2);
        float fastest = 0.0f;
        for (int second = 0; second < 8; ++second) {
            run(*vehicle, SECOND, {.m_throttle = -1.0f});
            fastest = std::max(fastest, -vehicle->speed());
        }
        return fastest;
    };
    EXPECT_GT(fastestBackwards(BodyStyle::SALOON), 8.0f);
    EXPECT_NEAR(fastestBackwards(BodyStyle::RACING_BIKE), 1.4f, 0.5f);
    EXPECT_NEAR(fastestBackwards(BodyStyle::BICYCLE), 1.4f, 0.5f);
}

TEST_F(DrivenVehicleIntegrationTest, RollsToAStopWithoutTheEngine) {
    const std::unique_ptr<DrivenVehicle> driven = this->driven(*m_vehicle);
    run(*driven, SECOND / 2);
    driven->launch(10.0f);
    run(*driven, 5 * SECOND);
    EXPECT_LT(driven->speed(), 9.5f);
    EXPECT_GT(driven->speed(), 5.0f);
}

TEST_F(DrivenVehicleIntegrationTest, AKnockAtParkingSpeedLeavesNoDent) {
    addWall(m_vehicle->frame().m_nose + 2.0f);
    const std::unique_ptr<DrivenVehicle> driven = this->driven(*m_vehicle);
    run(*driven, SECOND / 2);
    push(*driven, 2.8f);
    run(*driven, 3 * SECOND);
    EXPECT_FALSE(m_vehicle->damage().dents().isDented());
    EXPECT_FLOAT_EQ(m_vehicle->damage().engineDamage(), 0.0f);
}

TEST_F(DrivenVehicleIntegrationTest, LandsFromAJumpWithoutADent) {
    const std::unique_ptr<DrivenVehicle> driven = this->driven(*m_vehicle, {.translation = {0.0f, 1.3f, 0.0f}});
    push(*driven, 15.0f);
    run(*driven, 3 * SECOND);
    EXPECT_FALSE(m_vehicle->damage().dents().isDented());
}

TEST_F(DrivenVehicleIntegrationTest, LightThingsLeaveNoDent) {
    const std::unique_ptr<DrivenVehicle> driven = this->driven(*m_vehicle);
    run(*driven, SECOND / 2);
    const std::optional<Physics::BodyId> crate = m_world->createBody(
        {.m_shape = Physics::Shape::box({0.45f, 0.45f, 0.45f}).value(),
         .m_position = {0.0f, 0.5f, m_vehicle->frame().m_nose + 3.0f},
         .m_mass = 60.0f});
    ASSERT_TRUE(crate.has_value());
    push(*driven, 20.0f);
    run(*driven, SECOND);
    EXPECT_GT(m_world->position(*crate).value().z, m_vehicle->frame().m_nose + 6.0f);
    EXPECT_FALSE(m_vehicle->damage().dents().isDented());
}

TEST_F(DrivenVehicleIntegrationTest, AWallThatItSlidesAlongScratchesItsSide) {
    const float side = m_vehicle->frame().m_halfWidth;
    addBox({side + 0.55f, 1.0f, 30.0f}, {0.5f, 1.0f, 40.0f});
    const std::unique_ptr<DrivenVehicle> driven = this->driven(*m_vehicle);
    run(*driven, SECOND / 2);
    m_world->setLinearVelocity(driven->body(), {0.8f, 0.0f, 14.0f});

    run(*driven, SECOND, {.m_steer = 0.3f});

    const Vehicles::ScrapeMap& scrapes = m_vehicle->damage().scrapes();
    ASSERT_TRUE(scrapes.isScraped());
    const auto most = [&](float across) {
        float found = 0.0f;
        for (float up = 0.3f; up < 1.0f; up += 0.05f) {
            for (float along = -1.5f; along < 1.6f; along += 0.1f) {
                found = std::max(found, scrapes.at({across * side, up, along}, {across, 0.0f, 0.0f}));
            }
        }
        return found;
    };
    EXPECT_GT(most(1.0f), 0.15f);
    EXPECT_FLOAT_EQ(most(-1.0f), 0.0f);
}

TEST_F(DrivenVehicleIntegrationTest, IsNotScratchedWhenItTakesNoDamage) {
    addBox({m_vehicle->frame().m_halfWidth + 0.55f, 1.0f, 30.0f}, {0.5f, 1.0f, 40.0f});
    const std::unique_ptr<DrivenVehicle> driven =
        this->driven(*m_vehicle, {}, {.m_layer = VEHICLES, .m_looseLayer = LOOSE, .m_damage = 0.0f});
    run(*driven, SECOND / 2);
    m_world->setLinearVelocity(driven->body(), {0.8f, 0.0f, 14.0f});
    run(*driven, SECOND, {.m_steer = 0.3f});
    EXPECT_FALSE(m_vehicle->damage().scrapes().isScraped());
}

TEST_F(DrivenVehicleIntegrationTest, ADamagedEnginePullsLess) {
    const auto after = [this](float wear) {
        m_vehicle->repair();
        const std::unique_ptr<DrivenVehicle> driven = this->driven(*m_vehicle);
        run(*driven, SECOND / 2);
        m_vehicle->wearEngine(wear);
        run(*driven, 6 * SECOND, {.m_throttle = 1.0f});
        return driven->speed();
    };
    const float sound = after(0.0f);
    EXPECT_LT(after(0.6f), 0.85f * sound);
    EXPECT_NEAR(after(1.0f), 0.0f, 0.1f);
}

TEST_F(DrivenVehicleIntegrationTest, StillBrakesWhenItsEngineIsWrecked) {
    const std::unique_ptr<DrivenVehicle> driven = this->driven(*m_vehicle);
    run(*driven, SECOND / 2);
    m_vehicle->wearEngine(1.0f);
    driven->launch(15.0f);
    run(*driven, 3 * SECOND, {.m_throttle = -1.0f});
    EXPECT_LT(std::abs(driven->speed()), 1.0f);
}

TEST_F(DrivenVehicleIntegrationTest, ABentWheelPullsItAsideAndHoldsItBack) {
    const auto rolled = [this](bool isBent) {
        m_vehicle->repair();
        if (isBent) {
            m_vehicle->hit(
                {.m_point = m_vehicle->frame().wheelMiddle(0, true),
                 .m_velocity = {-14.0f, 0.0f, 0.0f},
                 .m_radius = 0.2f});
        }
        const std::unique_ptr<DrivenVehicle> driven = this->driven(*m_vehicle);
        run(*driven, SECOND / 2);
        driven->launch(15.0f);
        run(*driven, 3 * SECOND);
        return std::pair(m_world->position(driven->body()).value(), driven->speed());
    };
    const auto [straight, usualSpeed] = rolled(false);
    const auto [aside, slowerSpeed] = rolled(true);
    EXPECT_NEAR(straight.x, 0.0f, 0.2f);
    EXPECT_LT(aside.x, -1.0f);
    EXPECT_LT(slowerSpeed, usualSpeed - 0.3f);
}

TEST_F(DrivenVehicleIntegrationTest, TakesAsMuchDamageAsItIsToldTo) {
    addWall(m_vehicle->frame().m_nose + 3.0f);
    const auto dentAt = [this](float damage) {
        m_vehicle->repair();
        const std::unique_ptr<DrivenVehicle> driven = this->driven(*m_vehicle);
        driven->setDamage(damage);
        run(*driven, SECOND / 2);
        push(*driven, 14.0f);
        run(*driven, SECOND);
        return dentAtTheNose(*m_vehicle);
    };
    EXPECT_FLOAT_EQ(dentAt(0.0f), 0.0f);
    const float light = dentAt(0.6f);
    const float normal = dentAt(1.0f);
    EXPECT_GT(light, 0.02f);
    EXPECT_GT(normal, 1.3f * light);
    EXPECT_GT(dentAt(1.5f), 1.2f * normal);
}

TEST_F(DrivenVehicleIntegrationTest, NeedsRoomInTheWorld) {
    m_world = Physics::PhysicsWorld::create({.m_maxBodies = 1});
    addBox({0.0f, -1.0f, 0.0f}, {10.0f, 1.0f, 10.0f});
    EXPECT_EQ(DrivenVehicle::create(*m_world, *m_vehicle, {}, SETTINGS), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Driving
