#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "SailTrim.h"

namespace MakersDozen::Driving {
namespace {

using Junk::Core::Vec3;

constexpr float STEP = 1.0f / 60.0f;
constexpr float CLOSEST = 0.1f;
constexpr float WIDEST = 1.4f;

/// What a sail does in a wind.
struct Drawn {
    float m_angle = 0.0f;
    /// The least and the most that it bellies in the last second.
    float m_leastFill = 1.0f;
    float m_mostFill = -1.0f;
};

/// A sail that was in the wind `flow` for a while, hauled in by `hauled`.
Drawn drawnIn(SailTrim& trim, const Vec3& flow, float hauled) {
    Drawn drawn;
    for (int step = 0; step < 240; ++step) {
        trim.advance(flow, hauled, STEP);
        if (step >= 180) {
            drawn.m_leastFill = std::min(drawn.m_leastFill, trim.fill());
            drawn.m_mostFill = std::max(drawn.m_mostFill, trim.fill());
        }
    }
    drawn.m_angle = trim.angle();
    return drawn;
}

/// A wind that comes from `from` radians to the right of straight ahead.
Vec3 windFrom(float from) {
    return Vec3{std::sin(from), 0.0f, -std::cos(from)} * 5.0f;
}

TEST(SailTrimTest, SwingsOutToTheSideThatTheWindBlowsTo) {
    SailTrim trim(CLOSEST, WIDEST);
    EXPECT_GT(drawnIn(trim, windFrom(1.0f), 0.0f).m_angle, 0.9f);
    EXPECT_LT(drawnIn(trim, windFrom(-1.0f), 0.0f).m_angle, -0.9f);
}

TEST(SailTrimTest, FillsWhenItIsHauledInAndFluttersWhenItIsLoose) {
    SailTrim trim(CLOSEST, WIDEST);
    const Drawn hauled = drawnIn(trim, windFrom(1.2f), 1.0f);
    EXPECT_GT(hauled.m_leastFill, 0.95f);
    const Drawn loose = drawnIn(trim, windFrom(1.2f), 0.0f);
    EXPECT_LT(loose.m_mostFill, 0.6f);
    EXPECT_LT(loose.m_leastFill, 0.0f);
    EXPECT_GT(loose.m_angle, hauled.m_angle + 0.2f);
}

TEST(SailTrimTest, IsFartherOutTheMoreTheWindComesFromBehind) {
    SailTrim trim(CLOSEST, WIDEST);
    float before = 0.0f;
    for (const float from : {0.6f, 1.0f, 1.5f, 2.0f}) {
        const float angle = drawnIn(trim, windFrom(from), 1.0f).m_angle;
        EXPECT_GT(angle, before) << from;
        before = angle;
    }
    EXPECT_LE(before, WIDEST);
}

TEST(SailTrimTest, ComesNoCloserThanItIsHauled) {
    SailTrim trim(CLOSEST, WIDEST);
    EXPECT_NEAR(drawnIn(trim, windFrom(0.35f), 1.0f).m_angle, CLOSEST, 0.001f);
}

TEST(SailTrimTest, StaysOnItsSideUntilTheWindIsWellOnTheOther) {
    constexpr float BEHIND = std::numbers::pi_v<float>;
    SailTrim trim(CLOSEST, WIDEST);
    const float before = drawnIn(trim, windFrom(BEHIND - 0.1f), 1.0f).m_angle;
    EXPECT_GT(before, 1.0f);
    EXPECT_GT(drawnIn(trim, windFrom(-BEHIND + 0.1f), 1.0f).m_angle, 1.0f);
    EXPECT_LT(drawnIn(trim, windFrom(-BEHIND + 0.6f), 1.0f).m_angle, -1.0f);
}

TEST(SailTrimTest, HangsAsItIsInACalm) {
    SailTrim trim(CLOSEST, WIDEST);
    const float before = drawnIn(trim, windFrom(1.0f), 1.0f).m_angle;
    EXPECT_FLOAT_EQ(drawnIn(trim, {0.0f, 0.0f, 0.0f}, 0.0f).m_angle, before);
}

}  // namespace
}  // namespace MakersDozen::Driving
