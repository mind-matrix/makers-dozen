#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Water/FloatingHull.h"
#include "MakersDozen/Water/Foil.h"

namespace MakersDozen::Water {
namespace {

namespace Physics = Junk::Physics;
using Junk::Core::Quat;
using Junk::Core::Vec3;

constexpr float STEP = 1.0f / 60.0f;
constexpr float DEPTH = 0.3f;
constexpr float HEIGHT = 0.6f;
constexpr float LENGTH = 4.0f;
constexpr float MASS = 1600.0f;

/// A flat barge, `width` metres wide, whose bottom rises towards both ends by the slope `rise`.
std::vector<HullColumn> barge(float width, float rise = 0.0f) {
    constexpr int LENGTHWAYS = 8;
    constexpr int ACROSS = 4;
    std::vector<HullColumn> columns;
    for (int along = 0; along < LENGTHWAYS; ++along) {
        for (int across = 0; across < ACROSS; ++across) {
            const float x = ((static_cast<float>(across) + 0.5f) / static_cast<float>(ACROSS) - 0.5f) * width;
            const float z = ((static_cast<float>(along) + 0.5f) / static_cast<float>(LENGTHWAYS) - 0.5f) * LENGTH;
            columns.push_back(
                {.m_foot = {x, -DEPTH + rise * std::abs(z), z},
                 .m_normal = normalize(Vec3{0.0f, -1.0f, std::copysign(rise, z)}),
                 .m_area = width * LENGTH / static_cast<float>(LENGTHWAYS * ACROSS),
                 .m_height = HEIGHT - rise * std::abs(z)});
        }
    }
    return columns;
}

class FloatingHullTest : public testing::Test {
protected:
    void SetUp() override {
        m_world = Physics::PhysicsWorld::create({.m_maxBodies = 4});
        ASSERT_NE(m_world, nullptr);
    }

    /// Puts `hull` on the water, `width` metres wide and tilted to the side by `heel`.
    Physics::BodyId launch(float width, float heel = 0.0f, const Vec3& velocity = {}) {
        const std::optional<Physics::BodyId> body = m_world->createBody(
            {.m_shape = Physics::Shape::box({0.5f * width, DEPTH, 0.5f * LENGTH}).value(),
             .m_rotation = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, heel),
             .m_mass = MASS,
             .m_linearDamping = 0.0f,
             .m_allowSleeping = false});
        m_world->setLinearVelocity(*body, velocity);
        return *body;
    }

    /// Lets `hull` float for `seconds`.
    Floating run(const FloatingHull& hull, Physics::BodyId body, float seconds) {
        Floating floating;
        for (float passed = 0.0f; passed < seconds; passed += STEP) {
            floating = hull.push(*m_world, body, m_lake);
            m_world->step(STEP);
            hull.stir(*m_world, body, m_lake, STEP);
            m_lake.advance(STEP);
        }
        return floating;
    }

    [[nodiscard]] float height(Physics::BodyId body) const {
        return m_world->transform(body)->translation.y;
    }

    [[nodiscard]] float upright(Physics::BodyId body) const {
        return rotate(m_world->transform(body)->rotation, Vec3{0.0f, 1.0f, 0.0f}).y;
    }

    Lake m_lake{{.m_waves = 0.0f, .m_wind = {}, .m_gusts = 0.0f}};
    std::unique_ptr<Physics::PhysicsWorld> m_world;
};

TEST_F(FloatingHullTest, SinksAsDeepAsItIsHeavy) {
    const FloatingHull hull(barge(2.0f), {});
    EXPECT_NEAR(hull.waterlineFor(MASS), -DEPTH + MASS / (WATER_DENSITY * 2.0f * LENGTH), 0.001f);
    EXPECT_GE(hull.waterlineFor(1.0e6f), HEIGHT - DEPTH - 0.001f);
    const Physics::BodyId body = launch(2.0f);
    const Floating floating = run(hull, body, 10.0f);
    EXPECT_NEAR(height(body), -hull.waterlineFor(MASS), 0.01f);
    EXPECT_NEAR(floating.m_volume, MASS / WATER_DENSITY, 0.02f);
    EXPECT_NEAR(floating.m_share, floating.m_volume / (2.0f * LENGTH * HEIGHT), 0.001f);
}

TEST_F(FloatingHullTest, RightsItself) {
    const FloatingHull hull(barge(2.0f), {});
    const Physics::BodyId body = launch(2.0f, 0.4f);
    EXPECT_LT(upright(body), 0.95f);
    run(hull, body, 8.0f);
    EXPECT_GT(upright(body), 0.999f);
}

TEST_F(FloatingHullTest, RidesTheWaves) {
    m_lake.setWeather({.m_waves = 0.6f, .m_wind = {0.0f, 0.0f, 5.0f}, .m_gusts = 0.0f});
    const FloatingHull hull(barge(2.0f), {});
    const Physics::BodyId body = launch(2.0f);
    run(hull, body, 5.0f);
    float lowest = 1.0f;
    float highest = -1.0f;
    for (int moment = 0; moment < 100; ++moment) {
        run(hull, body, 0.1f);
        lowest = std::min(lowest, height(body));
        highest = std::max(highest, height(body));
    }
    EXPECT_GT(highest - lowest, 0.1f);
    EXPECT_LT(highest - lowest, 0.8f);
}

TEST_F(FloatingHullTest, IsHeldBackByTheWater) {
    const FloatingHull hull(barge(2.0f), {});
    const Physics::BodyId body = launch(2.0f, 0.0f, {0.0f, 0.0f, 3.0f});
    run(hull, body, 3.0f);
    const float speed = m_world->linearVelocity(body)->z;
    EXPECT_LT(speed, 2.5f);
    EXPECT_GT(speed, 0.0f);
}

TEST_F(FloatingHullTest, IsHeldBackMostByItsWavesAtOneSpeed) {
    constexpr float WAVES = 0.2f;
    constexpr float FASTEST_WAVES = 3.0f;
    const FloatingHull hull(
        barge(2.0f), {.m_lift = 0.0f, .m_friction = 0.0f, .m_waves = WAVES, .m_waveSpeed = FASTEST_WAVES});
    const Physics::BodyId body = launch(2.0f);
    run(hull, body, 6.0f);
    const auto slowedBy = [&](float speed) {
        m_world->setLinearVelocity(body, {0.0f, 0.0f, speed});
        run(hull, body, STEP);
        return (speed - m_world->linearVelocity(body)->z) / STEP;
    };
    EXPECT_NEAR(slowedBy(FASTEST_WAVES), WAVES * 9.81f, 0.1f);
    EXPECT_LT(slowedBy(0.4f * FASTEST_WAVES), 0.05f);
    EXPECT_LT(slowedBy(2.5f * FASTEST_WAVES), 0.1f);
}

TEST_F(FloatingHullTest, RisesWhenItIsFast) {
    constexpr float RISE = 0.10f;
    const FloatingHull hull(barge(2.0f, RISE), {.m_lift = 1.0f, .m_waves = 0.0f});
    const Physics::BodyId slow = launch(2.0f);
    run(hull, slow, 6.0f);
    const float before = height(slow);
    float highest = before;
    for (int moment = 0; moment < 60; ++moment) {
        const Vec3 velocity = m_world->linearVelocity(slow).value();
        m_world->setLinearVelocity(slow, {0.0f, velocity.y, 14.0f});
        run(hull, slow, 0.05f);
        highest = std::max(highest, height(slow));
    }
    EXPECT_GT(highest, before + 0.05f);
}

TEST_F(FloatingHullTest, LeavesAWake) {
    const FloatingHull hull(barge(2.0f, 0.10f), {});
    const Physics::BodyId body = launch(2.0f, 0.0f, {0.0f, 0.0f, 8.0f});
    run(hull, body, 0.5f);
    EXPECT_GT(m_lake.wakes().at(0.0f, 1.0f).m_foam, 0.02f);
}

TEST_F(FloatingHullTest, ThrowsUpSprayAtItsSidesWhenItIsFast) {
    const FloatingHull hull(barge(2.0f, 0.10f), {});
    const Physics::BodyId body = launch(2.0f);
    run(hull, body, 1.0f);
    EXPECT_TRUE(m_lake.spray().puffs().empty());
    m_world->setLinearVelocity(body, {0.0f, 0.0f, 12.0f});
    run(hull, body, 0.3f);
    ASSERT_GT(m_lake.spray().puffs().size(), 20U);
    float aside = 0.0f;
    float outwards = 0.0f;
    std::size_t leftwards = 0;
    for (const Puff& puff : m_lake.spray().puffs()) {
        aside += std::abs(puff.m_at.x);
        EXPECT_LT(std::abs(puff.m_at.y), 0.5f);
        leftwards += puff.m_at.x > 0.0f ? 1U : 0U;
        outwards += std::copysign(puff.m_velocity.x, puff.m_at.x * puff.m_velocity.x);
    }
    EXPECT_GT(leftwards, m_lake.spray().puffs().size() / 4);
    EXPECT_LT(leftwards, m_lake.spray().puffs().size() * 3 / 4);
    EXPECT_GT(aside / static_cast<float>(m_lake.spray().puffs().size()), 0.75f);
    EXPECT_GT(outwards / static_cast<float>(m_lake.spray().puffs().size()), 0.4f);
}

}  // namespace
}  // namespace MakersDozen::Water
