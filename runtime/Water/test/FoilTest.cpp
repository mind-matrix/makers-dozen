#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

#include "MakersDozen/Water/Foil.h"

namespace MakersDozen::Water {
namespace {

using Junk::Core::Vec3;

constexpr Foil KEEL{.m_area = 0.4f, .m_slope = 4.0f, .m_stall = 0.3f, .m_drag = 0.01f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};

/// The force on the keel in a flow of `speed` metres a second that comes from `angle` radians to the right of ahead.
Vec3 forceAt(float angle, float speed) {
    return foilForce(KEEL, Vec3{std::sin(angle), 0.0f, -std::cos(angle)} * speed, AHEAD, LEFT, WATER_DENSITY);
}

TEST(FoilTest, FeelsNothingInStillWater) {
    EXPECT_EQ(length(forceAt(0.2f, 0.0f)), 0.0f);
}

TEST(FoilTest, BarelyHoldsBackAlongTheFlow) {
    const Vec3 force = forceAt(0.0f, 2.0f);
    EXPECT_NEAR(force.x, 0.0f, 0.001f);
    EXPECT_NEAR(force.z, -0.5f * WATER_DENSITY * KEEL.m_area * 4.0f * KEEL.m_drag, 0.01f);
}

TEST(FoilTest, IsPushedAsideByAFlowFromTheSide) {
    constexpr float ANGLE = 0.1f;
    const Vec3 force = forceAt(ANGLE, 3.0f);
    const float lift = 0.5f * WATER_DENSITY * KEEL.m_area * 9.0f * KEEL.m_slope * ANGLE;
    EXPECT_NEAR(force.x, lift, 0.05f * lift);
    EXPECT_GT(force.x, 10.0f * std::abs(force.z));
    EXPECT_NEAR(forceAt(-ANGLE, 3.0f).x, -force.x, 0.01f * lift);
}

TEST(FoilTest, IsPulledForwardsLikeASail) {
    EXPECT_GT(forceAt(0.25f, 3.0f).z, 0.0f);
}

TEST(FoilTest, LosesItsLiftWhenItStalls) {
    const float before = forceAt(0.29f, 2.0f).x;
    const float beyond = forceAt(0.60f, 2.0f).x;
    EXPECT_LT(beyond, before);
}

TEST(FoilTest, StandsAcrossTheFlowLikeAPlate) {
    const Vec3 force = forceAt(0.5f * std::numbers::pi_v<float>, 2.0f);
    EXPECT_GT(force.x, 0.5f * WATER_DENSITY * KEEL.m_area * 4.0f);
    EXPECT_NEAR(force.z, 0.0f, 0.01f * force.x);
}

TEST(FoilTest, GrowsWithTheSquareOfTheSpeed) {
    EXPECT_NEAR(length(forceAt(0.2f, 4.0f)), 4.0f * length(forceAt(0.2f, 2.0f)), 0.1f);
}

TEST(FoilTest, IsTheSameInAFlowFromBehind) {
    const float angle = std::numbers::pi_v<float> - 0.2f;
    EXPECT_NEAR(forceAt(angle, 2.0f).x, forceAt(0.2f, 2.0f).x, 0.1f);
    EXPECT_GT(forceAt(std::numbers::pi_v<float>, 2.0f).z, 0.0f);
}

}  // namespace
}  // namespace MakersDozen::Water
