#include <gtest/gtest.h>

#include <algorithm>

#include "Engine.h"

namespace MakersDozen::Driving {
namespace {

constexpr float STEP = 1.0f / 60.0f;
constexpr int SECOND = 60;
constexpr EngineLimits LIMITS{.m_torque = 300.0f, .m_maxRpm = 6000.0f, .m_power = 90.0e3f, .m_topSpeed = 60.0f};

/// Runs `engine` for `seconds`; the result is how damaged it is after that.
float runFor(Engine& engine, int seconds, float damage, float opened) {
    for (int step = 0; step < seconds * SECOND; ++step) {
        damage += engine.run(STEP, damage, opened);
    }
    return damage;
}

TEST(EngineTest, OpensTheThrottleAsFarAsTheDriverWantsAtLowSpeed) {
    const Engine engine(LIMITS);
    EXPECT_FLOAT_EQ(engine.throttle(1.0f, 1000.0f, 5.0f), 1.0f);
    EXPECT_FLOAT_EQ(engine.throttle(0.4f, 1000.0f, 5.0f), 0.4f);
    EXPECT_FLOAT_EQ(engine.throttle(0.0f, 1000.0f, 5.0f), 0.0f);
}

TEST(EngineTest, GivesNoMoreThanItsPower) {
    const Engine engine(LIMITS);
    constexpr float FAST = 3960.0f;
    constexpr float RADIANS_A_SECOND = 414.69f;

    const float opened = engine.throttle(1.0f, FAST, 30.0f);

    EXPECT_NEAR(opened * LIMITS.m_torque * RADIANS_A_SECOND, LIMITS.m_power, 0.01f * LIMITS.m_power);
}

TEST(EngineTest, StopsPullingAtItsTopSpeed) {
    const Engine engine(LIMITS);
    EXPECT_GT(engine.throttle(1.0f, 1500.0f, 59.0f), 0.99f);
    EXPECT_NEAR(engine.throttle(1.0f, 1500.0f, 60.0f), 0.5f, 0.01f);
    EXPECT_FLOAT_EQ(engine.throttle(1.0f, 1500.0f, 61.0f), 0.0f);
}

TEST(EngineTest, StaysCoolAndWholeWithoutDamage) {
    Engine engine(LIMITS);
    EXPECT_FLOAT_EQ(runFor(engine, 120, 0.0f, 1.0f), 0.0f);
    EXPECT_FLOAT_EQ(engine.condition().m_temperature, 90.0f);
    EXPECT_FLOAT_EQ(engine.condition().m_power, 1.0f);
}

TEST(EngineTest, LosesPowerTheMoreItIsDamaged) {
    Engine engine(LIMITS);
    float before = 1.0f;
    for (const float damage : {0.1f, 0.3f, 0.6f, 0.9f}) {
        static_cast<void>(engine.run(STEP, damage, 0.0f));
        EXPECT_LT(engine.condition().m_power, before) << damage;
        EXPECT_GT(engine.condition().m_power, 0.4f) << damage;
        before = engine.condition().m_power;
    }
}

TEST(EngineTest, SavesItselfWhenItIsTooHotUntilItHasCooledDown) {
    Engine engine(LIMITS);
    constexpr float LEAKING = 0.4f;
    static_cast<void>(runFor(engine, 5, LEAKING, 1.0f));
    ASSERT_FALSE(engine.condition().m_isOverheated);
    const float before = engine.condition().m_power;

    static_cast<void>(runFor(engine, 60, LEAKING, 1.0f));
    EXPECT_GT(engine.condition().m_temperature, 110.0f);
    EXPECT_TRUE(engine.condition().m_isOverheated);
    EXPECT_LT(engine.condition().m_power, 0.5f * before);

    static_cast<void>(runFor(engine, 60, LEAKING, 0.0f));
    EXPECT_FALSE(engine.condition().m_isOverheated);
    EXPECT_FLOAT_EQ(engine.condition().m_power, before);
}

TEST(EngineTest, DrivenOnWithoutCoolantItWearsOut) {
    Engine engine(LIMITS);
    EXPECT_FLOAT_EQ(runFor(engine, 240, 0.8f, 1.0f), 1.0f);
    EXPECT_FLOAT_EQ(engine.throttle(1.0f, 1000.0f, 5.0f), 0.0f);
}

TEST(EngineTest, IdlingWithoutCoolantDoesNotWearItOut) {
    Engine engine(LIMITS);
    EXPECT_FLOAT_EQ(runFor(engine, 240, 0.8f, 0.0f), 0.8f);
}

TEST(EngineTest, MisfiresNowAndThenWhenItIsBadlyDamaged) {
    const auto missedOf = [](float damage) {
        Engine engine(LIMITS);
        int missed = 0;
        for (int step = 0; step < 60 * SECOND; ++step) {
            static_cast<void>(engine.run(STEP, damage, 0.1f));
            missed += engine.throttle(1.0f, 1000.0f, 5.0f) == 0.0f ? 1 : 0;
        }
        return static_cast<float>(missed) / (60.0f * SECOND);
    };
    EXPECT_FLOAT_EQ(missedOf(0.3f), 0.0f);
    EXPECT_NEAR(missedOf(0.9f), 0.38f, 0.10f);
}

TEST(EngineTest, IsCoolAndStrongAfterARepair) {
    Engine engine(LIMITS);
    static_cast<void>(runFor(engine, 240, 0.8f, 1.0f));

    engine.repair();

    EXPECT_FLOAT_EQ(engine.condition().m_damage, 0.0f);
    EXPECT_FLOAT_EQ(engine.condition().m_temperature, 90.0f);
    EXPECT_FLOAT_EQ(engine.throttle(1.0f, 1000.0f, 5.0f), 1.0f);
}

}  // namespace
}  // namespace MakersDozen::Driving
