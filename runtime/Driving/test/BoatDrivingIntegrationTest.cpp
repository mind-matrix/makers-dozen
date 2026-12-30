#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <string_view>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MeshRenderer.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/RhiVulkan/VulkanContext.h"
#include "MakersDozen/Driving/Course.h"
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
using Vehicles::TestSupport::everyBoat;
using Vehicles::TestSupport::SampleRecipe;
using Vehicles::TestSupport::usual;

constexpr float STEP = 1.0f / 60.0f;
constexpr int SECOND = 60;
constexpr float QUARTER_TURN = 0.5f * std::numbers::pi_v<float>;
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Water::Weather CALM{.m_waves = 0.0f, .m_wind = {0.001f, 0.0f, 0.0f}, .m_gusts = 0.0f};
/// The wind that `topSpeedOf` is for, from the right.
constexpr Water::Weather BREEZE{.m_waves = 0.0f, .m_wind = {4.5f, 0.0f, 0.0f}, .m_gusts = 0.0f};

/// Drives boats over a lake. They need a device to be drawn with: the tests are skipped without.
class BoatDrivingIntegrationTest : public testing::Test {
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
        m_vehicle = m_kit->vehicle(usual(BodyStyle::MOTOR_BOAT));
        ASSERT_NE(m_vehicle, nullptr);
        m_world = Physics::PhysicsWorld::create({.m_maxBodies = 64});
        ASSERT_NE(m_world, nullptr);
    }

    /// A boat of `recipe` at `place` on the lake.
    [[nodiscard]] std::unique_ptr<DrivenVehicle>
    afloat(const Vehicles::VehicleRecipe& recipe, const Water::Weather& weather = CALM, const Transform& place = {}) {
        EXPECT_TRUE(m_vehicle->show(recipe));
        m_vehicle->repair();
        m_lake = Water::Lake(weather);
        std::unique_ptr<DrivenVehicle> boat = DrivenVehicle::create(*m_world, *m_vehicle, place, {.m_lake = &m_lake});
        EXPECT_NE(boat, nullptr);
        return boat;
    }

    /// Steps the world; the result has the bits of the parts that came off.
    PartSet run(DrivenVehicle& boat, int steps, const Controls& controls = {}) {
        PartSet torn = 0;
        for (int step = 0; step < steps; ++step) {
            m_lake.wakes().follow(boat.place().m_body.translation);
            boat.drive(controls, STEP);
            EXPECT_TRUE(m_world->step(STEP));
            torn |= boat.advance(STEP);
            m_lake.advance(STEP);
        }
        return torn;
    }

    /// 1 for level and 0 for on its side.
    [[nodiscard]] static float uprightOf(const DrivenVehicle& boat) {
        return rotate(boat.place().m_body.rotation, UP).y;
    }

    [[nodiscard]] static Vec3 headingOf(const DrivenVehicle& boat) {
        return rotate(boat.place().m_body.rotation, Vec3{0.0f, 0.0f, 1.0f});
    }

    inline static std::unique_ptr<Rhi::RenderDeviceInterface> s_device;

    std::unique_ptr<Render::ForwardRenderer> m_renderer;
    std::unique_ptr<Render::SceneGraph> m_scene;
    std::unique_ptr<VehicleKit> m_kit;
    std::unique_ptr<Vehicle> m_vehicle;
    std::unique_ptr<Physics::PhysicsWorld> m_world;
    Water::Lake m_lake{CALM};
};

/// Whether `lake` has any foam around `middle`.
bool foamsAround(const Water::Lake& lake, const Vec3& middle) {
    for (float x = -8.0f; x <= 8.0f; x += Water::WakeMap::CELL) {
        for (float z = -8.0f; z <= 8.0f; z += Water::WakeMap::CELL) {
            if (lake.wakes().at(middle.x + x, middle.z + z).m_foam > 0.1f) {
                return true;
            }
        }
    }
    return false;
}

TEST_F(BoatDrivingIntegrationTest, FloatsLevelWhereItIsPut) {
    for (const SampleRecipe& sample : everyBoat()) {
        SCOPED_TRACE(sample.m_name);
        const std::unique_ptr<DrivenVehicle> boat = afloat(sample.m_recipe);
        run(*boat, 4 * SECOND);
        EXPECT_LT(length(boat->place().m_body.translation), 0.05f);
        EXPECT_GT(uprightOf(*boat), std::cos(0.02f));
        EXPECT_LT(length(boat->velocity()), 0.05f);
    }
}

TEST_F(BoatDrivingIntegrationTest, RightsItselfWhenItIsTilted) {
    for (const SampleRecipe& sample : everyBoat()) {
        SCOPED_TRACE(sample.m_name);
        const std::unique_ptr<DrivenVehicle> boat =
            afloat(sample.m_recipe, CALM, {.rotation = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, 0.4f)});
        run(*boat, 6 * SECOND);
        EXPECT_GT(uprightOf(*boat), std::cos(0.05f));
    }
}

TEST_F(BoatDrivingIntegrationTest, GoesAboutAsFastAsItsTopSpeed) {
    for (auto style = static_cast<std::size_t>(BodyStyle::ROWING_BOAT);
         style < static_cast<std::size_t>(BodyStyle::LIGHT_HELICOPTER);
         ++style) {
        SCOPED_TRACE(style);
        const Vehicles::VehicleRecipe recipe = usual(static_cast<BodyStyle>(style));
        const std::unique_ptr<DrivenVehicle> boat = afloat(recipe, Vehicles::isSailed(recipe.m_body) ? BREEZE : CALM);
        run(*boat, 30 * SECOND, {.m_throttle = 1.0f});
        const Vec3 before = boat->place().m_body.translation;
        run(*boat, 5 * SECOND, {.m_throttle = 1.0f});

        const float fastest = topSpeedOf(recipe, m_vehicle->frame());
        EXPECT_NEAR(length(boat->place().m_body.translation - before) / 5.0f, fastest, 0.1f * fastest);
    }
}

TEST_F(BoatDrivingIntegrationTest, TurnsTheWayItIsSteered) {
    for (const SampleRecipe& sample : everyBoat()) {
        for (const float steer : {1.0f, -1.0f}) {
            SCOPED_TRACE(sample.m_name + (steer > 0.0f ? " left" : " right"));
            const bool isSailed = Vehicles::isSailed(sample.m_recipe.m_body);
            const Water::Weather weather{.m_waves = 0.0f, .m_wind = {0.0f, 0.0f, isSailed ? 4.5f : 0.001f}};
            const std::unique_ptr<DrivenVehicle> boat = afloat(sample.m_recipe, weather);
            run(*boat, 4 * SECOND, {.m_throttle = 0.5f});
            float most = 0.0f;
            for (int half = 0; half < 12; ++half) {
                run(*boat, SECOND / 2, {.m_throttle = 0.5f, .m_steer = steer});
                most = std::max(most, headingOf(*boat).x * steer);
            }
            EXPECT_GT(most, 0.5f);
            EXPECT_FALSE(boat->isDown());
        }
    }
}

TEST_F(BoatDrivingIntegrationTest, RidesOutRoughWater) {
    for (auto style = static_cast<std::size_t>(BodyStyle::ROWING_BOAT);
         style < static_cast<std::size_t>(BodyStyle::LIGHT_HELICOPTER);
         ++style) {
        SCOPED_TRACE(style);
        const std::unique_ptr<DrivenVehicle> boat =
            afloat(usual(static_cast<BodyStyle>(style)), {.m_waves = 0.4f, .m_wind = {6.0f, 0.0f, 0.0f}});
        for (const float steer : {0.0f, 0.6f, -0.6f, 0.0f}) {
            run(*boat, 5 * SECOND, {.m_throttle = 1.0f, .m_steer = steer});
            EXPECT_FALSE(boat->isDown());
            EXPECT_GT(uprightOf(*boat), 0.4f);
            EXPECT_LT(std::abs(boat->place().m_body.translation.y), 2.0f);
        }
    }
}

TEST_F(BoatDrivingIntegrationTest, SailsTowardsTheWindButNotStraightIntoIt) {
    for (const BodyStyle style : {BodyStyle::SAILING_DINGHY, BodyStyle::CATAMARAN, BodyStyle::SAILING_YACHT}) {
        SCOPED_TRACE(static_cast<int>(style));
        const auto progress = [&](float away) {
            const std::unique_ptr<DrivenVehicle> boat = afloat(
                usual(style),
                {.m_waves = 0.0f, .m_wind = {0.0f, 0.0f, -4.5f}, .m_gusts = 0.0f},
                {.rotation = Quat::fromAxisAngle(UP, away)});
            for (int step = 0; step < 25 * SECOND; ++step) {
                const Vec3 ahead = headingOf(*boat);
                const float off = std::remainder(away - std::atan2(ahead.x, ahead.z), 4.0f * QUARTER_TURN);
                run(*boat, 1, {.m_throttle = 1.0f, .m_steer = std::clamp(4.0f * off, -1.0f, 1.0f)});
            }
            return boat->velocity();
        };
        const float tacking = progress(0.75f).z;
        EXPECT_GT(tacking, 0.45f);
        EXPECT_LT(progress(0.0f).z, 0.8f * tacking);
        EXPECT_GT(length(progress(QUARTER_TURN)), 1.2f);
    }
}

TEST_F(BoatDrivingIntegrationTest, ItsSailsGoToTheSideThatTheWindBlowsTo) {
    const std::unique_ptr<DrivenVehicle> boat = afloat(usual(BodyStyle::SAILING_DINGHY), BREEZE);
    run(*boat, 3 * SECOND, {.m_throttle = 1.0f});
    const Vehicles::BoatPlace& place = boat->place().m_boat;
    EXPECT_GT(place.m_boom, 0.3f);
    EXPECT_GT(place.m_jib, 0.2f);
    EXPECT_GT(place.m_mainFill, 0.8f);
}

TEST_F(BoatDrivingIntegrationTest, LosesItsWayOnceItIsLeftAlone) {
    for (const BodyStyle style : {BodyStyle::KAYAK, BodyStyle::JET_SKI, BodyStyle::MOTOR_BOAT}) {
        const std::unique_ptr<DrivenVehicle> boat = afloat(usual(style));
        run(*boat, 12 * SECOND, {.m_throttle = 1.0f});
        const float before = boat->speed();
        run(*boat, 4 * SECOND);
        EXPECT_LT(boat->speed(), 0.85f * before);
        run(*boat, 4 * SECOND, {.m_throttle = -1.0f});
        EXPECT_LT(boat->speed(), 0.7f * before);
    }
}

TEST_F(BoatDrivingIntegrationTest, AMotorOutOfTheWaterPushesNothing) {
    const std::unique_ptr<DrivenVehicle> boat =
        afloat(usual(BodyStyle::JET_SKI), CALM, {.translation = {0.0f, 30.0f, 0.0f}});
    run(*boat, SECOND, {.m_throttle = 1.0f});
    EXPECT_LT(std::abs(boat->velocity().z), 0.05f);
    EXPECT_GT(boat->engineRpm(), 5000.0f);
}

TEST_F(BoatDrivingIntegrationTest, LeavesAWakeWhereItWent) {
    const std::unique_ptr<DrivenVehicle> boat = afloat(usual(BodyStyle::MOTOR_BOAT));
    run(*boat, 2 * SECOND);
    EXPECT_FALSE(foamsAround(m_lake, boat->place().m_body.translation));
    EXPECT_TRUE(m_lake.spray().puffs().empty());
    run(*boat, 6 * SECOND, {.m_throttle = 1.0f});
    EXPECT_FALSE(m_lake.spray().puffs().empty());
    EXPECT_TRUE(foamsAround(m_lake, boat->place().m_body.translation - headingOf(*boat) * 9.0f));
}

TEST_F(BoatDrivingIntegrationTest, IsRightedOnceTheDriverWantsToGoOn) {
    const std::unique_ptr<DrivenVehicle> boat = afloat(usual(BodyStyle::SAILING_DINGHY));
    m_world->setTransform(boat->body(), {0.0f, 0.3f, 0.0f}, Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, 2.6f));
    run(*boat, 6 * SECOND);
    EXPECT_TRUE(boat->isDown());
    EXPECT_LT(uprightOf(*boat), 0.6f);

    run(*boat, 2 * SECOND, {.m_throttle = 0.2f});
    EXPECT_FALSE(boat->isDown());
    EXPECT_GT(uprightOf(*boat), 0.95f);
}

TEST_F(BoatDrivingIntegrationTest, AFastBoatIsHurtByAWall) {
    ASSERT_TRUE(m_world
                    ->createBody(
                        {.m_shape = Physics::Shape::box({6.0f, 2.0f, 0.5f}).value(),
                         .m_motion = Physics::MotionType::STATIC,
                         .m_position = {0.0f, 0.0f, 10.0f}})
                    .has_value());
    const std::unique_ptr<DrivenVehicle> boat = afloat(usual(BodyStyle::MOTOR_BOAT));
    const auto dentAtTheBow = [this] {
        const Vehicles::VehicleFrame& frame = m_vehicle->frame();
        const Vec3 bow{0.0f, frame.m_waist.at(frame.m_nose), frame.m_nose};
        return length(m_vehicle->damage().dents().at(bow).m_shift);
    };
    EXPECT_EQ(dentAtTheBow(), 0.0f);
    boat->launch(14.0f);
    run(*boat, SECOND);
    EXPECT_GT(dentAtTheBow(), 0.03f);
    EXPECT_LT(boat->place().m_body.translation.z, 10.0f);
}

TEST_F(BoatDrivingIntegrationTest, AMirrorThatIsKnockedOffDriftsOnTheWater) {
    ASSERT_TRUE(m_vehicle->show(usual(BodyStyle::JET_SKI)));
    const Vec3 mirror = center(m_vehicle->boundsOf(Part::MIRROR_LEFT));
    ASSERT_TRUE(m_world
                    ->createBody(
                        {.m_shape = Physics::Shape::box({0.05f, 0.35f, 0.05f}).value(),
                         .m_motion = Physics::MotionType::STATIC,
                         .m_position = {mirror.x, mirror.y + 0.45f, 6.0f}})
                    .has_value());
    const std::unique_ptr<DrivenVehicle> boat = afloat(usual(BodyStyle::JET_SKI));
    const std::uint32_t before = m_world->bodyCount();
    boat->launch(9.0f);
    const PartSet torn = run(*boat, 6 * SECOND);
    EXPECT_EQ(torn, setOf(Part::MIRROR_LEFT));
    EXPECT_EQ(m_world->bodyCount(), before);
    const Physics::QueryFilter loose{.m_layers = 1U << 2U};
    const Physics::Shape surface = Physics::Shape::box({30.0f, 0.4f, 60.0f}).value();
    EXPECT_EQ(m_world->overlap(surface, {0.0f, 0.0f, 0.0f}, {}, loose).size(), 1U);
}

TEST_F(BoatDrivingIntegrationTest, NeedsALake) {
    ASSERT_TRUE(m_vehicle->show(usual(BodyStyle::KAYAK)));
    EXPECT_EQ(DrivenVehicle::create(*m_world, *m_vehicle, {}), nullptr);
    EXPECT_EQ(m_world->bodyCount(), 0U);
}

TEST_F(BoatDrivingIntegrationTest, StartsAgainWhereItIsTold) {
    const std::unique_ptr<DrivenVehicle> boat = afloat(usual(BodyStyle::INFLATABLE_BOAT));
    run(*boat, 4 * SECOND, {.m_throttle = 1.0f, .m_steer = 0.5f});
    const Transform start{.translation = {3.0f, 0.0f, -2.0f}, .rotation = Quat::fromAxisAngle(UP, 1.0f)};
    boat->reset(start);
    run(*boat, SECOND);
    EXPECT_LT(length(boat->place().m_body.translation - start.translation), 0.05f);
    EXPECT_NEAR(headingOf(*boat).x, std::sin(1.0f), 0.02f);
}

TEST_F(BoatDrivingIntegrationTest, ACourseOnALakeFloats) {
    const std::unique_ptr<Course> course = Course::create(*m_renderer, *m_scene, *m_world);
    ASSERT_NE(course, nullptr);
    constexpr std::array KINDS{ObstacleKind::CRATE, ObstacleKind::BARREL, ObstacleKind::BUOY, ObstacleKind::CONE};
    std::array<Obstacle, KINDS.size()> obstacles{};
    for (std::size_t index = 0; index < KINDS.size(); ++index) {
        obstacles[index] = {.m_kind = KINDS[index], .m_position = {4.0f * static_cast<float>(index), 0.5f, 0.0f}};
    }
    const std::size_t shown = m_scene->componentEntities<Render::MeshRenderer>().size();
    m_lake = Water::Lake({.m_waves = 0.2f, .m_wind = {5.0f, 0.0f, 0.0f}});
    ASSERT_TRUE(course->setUp(obstacles, &m_lake));
    EXPECT_FALSE(m_world->castRay({50.0f, 5.0f, 0.0f}, {0.0f, -10.0f, 0.0f}).has_value());
    for (int step = 0; step < 12 * SECOND; ++step) {
        ASSERT_TRUE(m_world->step(STEP));
        m_lake.advance(STEP);
        course->advance();
    }
    course->draw();
    const auto entities = m_scene->componentEntities<Render::MeshRenderer>();
    ASSERT_EQ(entities.size(), shown + KINDS.size());
    for (std::size_t index = 0; index < KINDS.size(); ++index) {
        SCOPED_TRACE(index);
        const Transform place = *m_scene->localTransform(entities[shown + index]);
        EXPECT_LT(place.translation.y, 0.05f);
        EXPECT_GT(place.translation.y, -0.7f);
        EXPECT_GT(rotate(place.rotation, UP).y, 0.8f);
    }

    ASSERT_TRUE(course->setUp({}));
    EXPECT_TRUE(m_world->castRay({50.0f, 5.0f, 0.0f}, {0.0f, -10.0f, 0.0f}).has_value());
}

TEST_F(BoatDrivingIntegrationTest, ABuoyComesBackToWhereItIsMoored) {
    const std::unique_ptr<Course> course = Course::create(*m_renderer, *m_scene, *m_world);
    ASSERT_NE(course, nullptr);
    const std::array obstacles{
        Obstacle{.m_kind = ObstacleKind::BUOY, .m_position = {0.0f, -0.2f, 9.0f}},
        Obstacle{.m_kind = ObstacleKind::BARREL, .m_position = {1.2f, -0.2f, 9.0f}}};
    const std::unique_ptr<DrivenVehicle> boat = afloat(usual(BodyStyle::MOTOR_BOAT));
    ASSERT_TRUE(course->setUp(obstacles, &m_lake));
    const auto entities = m_scene->componentEntities<Render::MeshRenderer>();
    const auto placeOf = [&](std::size_t fromLast) {
        return m_scene->localTransform(entities[entities.size() - fromLast])->translation;
    };
    boat->launch(9.0f);
    float farthest = 0.0f;
    for (int step = 0; step < 16 * SECOND; ++step) {
        run(*boat, 1, {.m_throttle = 0.6f});
        course->advance();
        course->draw();
        farthest = std::max(farthest, length(placeOf(2) - obstacles[0].m_position));
    }
    EXPECT_GT(farthest, 0.8f);
    EXPECT_LT(length(placeOf(2) - obstacles[0].m_position), 0.6f);
    EXPECT_GT(length(placeOf(1) - obstacles[1].m_position), 0.8f);
}

TEST_F(BoatDrivingIntegrationTest, LandAroundALakeStopsABoat) {
    const std::unique_ptr<Course> course = Course::create(*m_renderer, *m_scene, *m_world);
    ASSERT_NE(course, nullptr);
    constexpr float AWAY = 60.0f;
    constexpr float LAND = 0.6f;
    std::array<Vec3, 12> shore{};
    for (std::size_t corner = 0; corner < shore.size(); ++corner) {
        const float turn = 2.0f * std::numbers::pi_v<float> * static_cast<float>(corner) / 12.0f;
        shore[corner] = {AWAY * std::sin(turn), LAND, AWAY * std::cos(turn)};
    }
    ASSERT_TRUE(course->setUp({}, &m_lake, shore));
    for (const float along : {80.0f, 900.0f, 9000.0f}) {
        const auto land = m_world->castRay({0.0f, 5.0f, along}, {0.0f, -10.0f, 0.0f});
        ASSERT_TRUE(land.has_value()) << along;
        EXPECT_NEAR(5.0f - 10.0f * land->m_fraction, LAND, 0.01f);
    }
    EXPECT_FALSE(m_world->castRay({0.0f, 5.0f, 20.0f}, {0.0f, -10.0f, 0.0f}).has_value());

    const std::unique_ptr<DrivenVehicle> boat = afloat(usual(BodyStyle::MOTOR_BOAT));
    boat->launch(9.0f);
    run(*boat, 12 * SECOND, {.m_throttle = 0.6f});

    EXPECT_GT(boat->place().m_body.translation.z, 0.7f * AWAY);
    EXPECT_LT(boat->place().m_body.translation.z, AWAY + 10.0f);

    ASSERT_TRUE(course->setUp({}, &m_lake));
    EXPECT_FALSE(m_world->castRay({0.0f, 5.0f, 80.0f}, {0.0f, -10.0f, 0.0f}).has_value());
}

}  // namespace
}  // namespace MakersDozen::Driving
