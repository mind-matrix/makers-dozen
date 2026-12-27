#include <gtest/gtest.h>

#include <numbers>

#include "Junk/Core/Quat.h"
#include "LaneDriver.h"

namespace MakersDozen::VehicleGame {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;

constexpr Lane AHEAD{.m_across = 4.0f, .m_goesAhead = true, .m_speed = 15.0f};
constexpr Lane ONCOMING{.m_across = -4.0f, .m_goesAhead = false, .m_speed = 15.0f};

Transform at(float across, float heading) {
    return {.translation = {across, 0.0f, 100.0f}, .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, heading)};
}

class LaneDriverTest : public testing::TestWithParam<Lane> {
protected:
    /// The way the lane goes, turned to the left by `more`.
    [[nodiscard]] static float headingOf(float more = 0.0f) {
        return more + (GetParam().m_goesAhead ? 0.0f : std::numbers::pi_v<float>);
    }

    /// `metres` to the left of the middle of the lane, for its drivers.
    [[nodiscard]] static float leftBy(float metres) {
        return GetParam().m_across + (GetParam().m_goesAhead ? metres : -metres);
    }
};

TEST_P(LaneDriverTest, GoesStraightInTheMiddle) {
    const Driving::Controls controls = laneControls(GetParam(), at(leftBy(0.0f), headingOf()), 15.0f);
    EXPECT_NEAR(controls.m_steer, 0.0f, 0.001f);
    EXPECT_NEAR(controls.m_throttle, 0.0f, 0.001f);
    EXPECT_EQ(controls.m_brake, 0.0f);
}

TEST_P(LaneDriverTest, ReturnsToTheMiddle) {
    EXPECT_LT(laneControls(GetParam(), at(leftBy(1.0f), headingOf()), 15.0f).m_steer, -0.02f);
    EXPECT_GT(laneControls(GetParam(), at(leftBy(-1.0f), headingOf()), 15.0f).m_steer, 0.02f);
}

TEST_P(LaneDriverTest, TurnsBackWhenItPointsTheWrongWay) {
    EXPECT_LT(laneControls(GetParam(), at(leftBy(0.0f), headingOf(0.3f)), 15.0f).m_steer, -0.2f);
    EXPECT_GT(laneControls(GetParam(), at(leftBy(0.0f), headingOf(-0.3f)), 15.0f).m_steer, 0.2f);
}

TEST_P(LaneDriverTest, KeepsItsSpeed) {
    EXPECT_GT(laneControls(GetParam(), at(leftBy(0.0f), headingOf()), 5.0f).m_throttle, 0.5f);
    EXPECT_EQ(laneControls(GetParam(), at(leftBy(0.0f), headingOf()), 20.0f).m_throttle, 0.0f);
}

TEST_P(LaneDriverTest, StopsBehindOthers) {
    const Transform body = at(leftBy(0.0f), headingOf());
    EXPECT_EQ(laneControls(GetParam(), body, 15.0f, 20.0f).m_brake, 1.0f);
    EXPECT_EQ(laneControls(GetParam(), body, 15.0f, 20.0f).m_throttle, 0.0f);
    EXPECT_EQ(laneControls(GetParam(), body, 2.0f, 20.0f).m_brake, 0.0f);
}

INSTANTIATE_TEST_SUITE_P(Lanes, LaneDriverTest, testing::Values(AHEAD, ONCOMING));

}  // namespace
}  // namespace MakersDozen::VehicleGame
